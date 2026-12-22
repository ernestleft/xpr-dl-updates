/*
 * xuper_mpv - libmpv bridge for Electron.
 *
 * Creates a child window inside the Electron window and lets mpv render into
 * it (mpv "wid"). JS controls playback through the mpv client API.
 */

#include <napi.h>
#include <windows.h>
#include <mpv/client.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

const wchar_t* kClassName = L"XuperMpvSurface";
std::once_flag g_classOnce;

LRESULT CALLBACK SurfaceProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

void EnsureWindowClass() {
    std::call_once(g_classOnce, []() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = SurfaceProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kClassName;
        wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        wc.style = CS_DBLCLKS;
        RegisterClassExW(&wc);
    });
}

Napi::Value Bool(Napi::Env env, bool value) {
    return Napi::Boolean::New(env, value);
}

}  // namespace

class MpvPlayer : public Napi::ObjectWrap<MpvPlayer> {
  public:
    static Napi::Object Init(Napi::Env env, Napi::Object exports) {
        Napi::Function func = DefineClass(env, "MpvPlayer",
            {
                InstanceMethod("create", &MpvPlayer::Create),
                InstanceMethod("load", &MpvPlayer::Load),
                InstanceMethod("stop", &MpvPlayer::Stop),
                InstanceMethod("setRect", &MpvPlayer::SetRect),
                InstanceMethod("setVisible", &MpvPlayer::SetVisible),
                InstanceMethod("alive", &MpvPlayer::Alive),
                InstanceMethod("raise", &MpvPlayer::Raise),
                InstanceMethod("command", &MpvPlayer::Command),
                InstanceMethod("getTime", &MpvPlayer::GetTime),
                InstanceMethod("state", &MpvPlayer::State),
                InstanceMethod("getProperty", &MpvPlayer::GetProperty),
                InstanceMethod("setProperty", &MpvPlayer::SetProperty),
                InstanceMethod("destroy", &MpvPlayer::DestroyMethod),
            });
        exports.Set("MpvPlayer", func);
        return exports;
    }

    MpvPlayer(const Napi::CallbackInfo& info) : Napi::ObjectWrap<MpvPlayer>(info) {}

    ~MpvPlayer() override { Destroy(); }

  private:
    HWND child_ = nullptr;
    mpv_handle* mpv_ = nullptr;
    std::thread eventThread_;
    std::atomic<bool> running_{false};
    std::mutex mu_;
    double timePos_ = 0;
    double duration_ = 0;
    bool paused_ = false;
    bool idle_ = true;
    bool eof_ = false;
    bool loaded_ = false;
    int endReason_ = -1;
    std::string endError_;
    std::string lastError_;

    void EventLoop() {
        while (running_) {
            mpv_event* event = mpv_wait_event(mpv_, 0.25);
            if (!event) continue;
            if (event->event_id == MPV_EVENT_SHUTDOWN) break;
            if (event->event_id == MPV_EVENT_FILE_LOADED) {
                std::lock_guard<std::mutex> lock(mu_);
                loaded_ = true;
                endReason_ = -1;
                endError_.clear();
                continue;
            }
            if (event->event_id == MPV_EVENT_END_FILE) {
                auto* end = static_cast<mpv_event_end_file*>(event->data);
                std::lock_guard<std::mutex> lock(mu_);
                loaded_ = false;
                eof_ = true;
                endReason_ = end ? static_cast<int>(end->reason) : -1;
                endError_ = (end && end->error < 0) ? mpv_error_string(end->error) : "";
                continue;
            }
            if (event->event_id != MPV_EVENT_PROPERTY_CHANGE || !event->data) continue;
            auto* prop = static_cast<mpv_event_property*>(event->data);
            if (!prop->name || !prop->data) continue;
            std::string name(prop->name);
            std::lock_guard<std::mutex> lock(mu_);
            if (name == "time-pos" && prop->format == MPV_FORMAT_DOUBLE) {
                timePos_ = *static_cast<double*>(prop->data);
            } else if (name == "duration" && prop->format == MPV_FORMAT_DOUBLE) {
                duration_ = *static_cast<double*>(prop->data);
            } else if (name == "pause" && prop->format == MPV_FORMAT_FLAG) {
                paused_ = *static_cast<int*>(prop->data) != 0;
            } else if (name == "core-idle" && prop->format == MPV_FORMAT_FLAG) {
                idle_ = *static_cast<int*>(prop->data) != 0;
            } else if (name == "eof-reached" && prop->format == MPV_FORMAT_FLAG) {
                eof_ = *static_cast<int*>(prop->data) != 0;
            }
        }
    }

    void Destroy() {
        running_ = false;
        if (mpv_) mpv_wakeup(mpv_);
        if (eventThread_.joinable()) eventThread_.join();
        if (mpv_) {
            mpv_terminate_destroy(mpv_);
            mpv_ = nullptr;
        }
        if (child_) {
            DestroyWindow(child_);
            child_ = nullptr;
        }
    }

    Napi::Value Create(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        if (child_ || info.Length() < 1 || !info[0].IsBuffer()) {
            return Bool(env, false);
        }
        auto buffer = info[0].As<Napi::Buffer<char>>();
        intptr_t raw = 0;
        std::memcpy(&raw, buffer.Data(), std::min(buffer.Length(), sizeof(raw)));
        HWND parent = reinterpret_cast<HWND>(raw);
        if (!parent) return Bool(env, false);
        int x = info.Length() > 1 && info[1].IsNumber() ? info[1].As<Napi::Number>().Int32Value() : 0;
        int y = info.Length() > 2 && info[2].IsNumber() ? info[2].As<Napi::Number>().Int32Value() : 0;
        int w = info.Length() > 3 && info[3].IsNumber() ? info[3].As<Napi::Number>().Int32Value() : 640;
        int h = info.Length() > 4 && info[4].IsNumber() ? info[4].As<Napi::Number>().Int32Value() : 360;
        EnsureWindowClass();
        child_ = CreateWindowExW(
            WS_EX_NOACTIVATE | WS_EX_NOPARENTNOTIFY, kClassName, L"",
            WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
            x, y, w, h, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!child_) return Bool(env, false);
        mpv_ = mpv_create();
        if (!mpv_) {
            DestroyWindow(child_);
            child_ = nullptr;
            return Bool(env, false);
        }
        mpv_set_option_string(mpv_, "wid", std::to_string(reinterpret_cast<intptr_t>(child_)).c_str());
        mpv_set_option_string(mpv_, "idle", "yes");
        mpv_set_option_string(mpv_, "osc", "no");
        mpv_set_option_string(mpv_, "input-default-bindings", "no");
        mpv_set_option_string(mpv_, "input-vo-keyboard", "no");
        mpv_set_option_string(mpv_, "terminal", "no");
        mpv_set_option_string(mpv_, "hwdec", "auto-safe");
        mpv_set_option_string(mpv_, "msg-level", "all=warn");
        mpv_set_option_string(mpv_, "keep-open", "no");
        mpv_set_option_string(mpv_, "force-window", "yes");
        mpv_set_option_string(mpv_, "audio-client-name", "mpv-electron-runtime");
        const char* d3dFlip = std::getenv("XUPER_MPV_D3D11_FLIP");
        if (d3dFlip && *d3dFlip) mpv_set_option_string(mpv_, "d3d11-flip", d3dFlip);
        if (mpv_initialize(mpv_) < 0) {
            Destroy();
            return Bool(env, false);
        }
        mpv_observe_property(mpv_, 0, "time-pos", MPV_FORMAT_DOUBLE);
        mpv_observe_property(mpv_, 0, "duration", MPV_FORMAT_DOUBLE);
        mpv_observe_property(mpv_, 0, "pause", MPV_FORMAT_FLAG);
        mpv_observe_property(mpv_, 0, "core-idle", MPV_FORMAT_FLAG);
        mpv_observe_property(mpv_, 0, "eof-reached", MPV_FORMAT_FLAG);
        running_ = true;
        eventThread_ = std::thread([this]() { EventLoop(); });
        return Bool(env, true);
    }

    Napi::Value Load(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        if (!mpv_ || info.Length() < 1 || !info[0].IsString()) return Bool(env, false);
        std::string url = info[0].As<Napi::String>().Utf8Value();
        {
            std::lock_guard<std::mutex> lock(mu_);
            loaded_ = false;
            eof_ = false;
            endReason_ = -1;
            endError_.clear();
            timePos_ = 0;
        }
        const char* cmd[] = {"loadfile", url.c_str(), "replace", nullptr};
        return Bool(env, mpv_command(mpv_, cmd) >= 0);
    }

    Napi::Value Stop(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        if (!mpv_) return Bool(env, false);
        const char* cmd[] = {"stop", nullptr};
        return Bool(env, mpv_command(mpv_, cmd) >= 0);
    }

    Napi::Value SetRect(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        if (!child_ || info.Length() < 4) return Bool(env, false);
        int x = info[0].As<Napi::Number>().Int32Value();
        int y = info[1].As<Napi::Number>().Int32Value();
        int w = std::max(1, info[2].As<Napi::Number>().Int32Value());
        int h = std::max(1, info[3].As<Napi::Number>().Int32Value());
        return Bool(env, MoveWindow(child_, x, y, w, h, TRUE) != 0);
    }

    Napi::Value SetVisible(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        if (!child_) return Bool(env, false);
        bool visible = info.Length() > 0 && info[0].ToBoolean().Value();
        ShowWindow(child_, visible ? SW_SHOWNA : SW_HIDE);
        return Bool(env, true);
    }

    Napi::Value Alive(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        return Bool(env, child_ != nullptr && IsWindow(child_) != 0);
    }

    Napi::Value Raise(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        if (!child_) return Bool(env, false);
        /* Chromium's compositor is another child window: keep our surface on
           top after maximize / fullscreen recreates or raises it. */
        return Bool(env, SetWindowPos(child_, HWND_TOP, 0, 0, 0, 0,
                                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE) != 0);
    }

    Napi::Value Command(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        if (!mpv_ || info.Length() < 1 || !info[0].IsArray()) return Bool(env, false);
        auto array = info[0].As<Napi::Array>();
        std::vector<std::string> owned;
        owned.reserve(array.Length());
        for (uint32_t i = 0; i < array.Length(); i++) {
            Napi::Value v = array.Get(i);
            owned.push_back(v.IsString() ? v.As<Napi::String>().Utf8Value() : v.ToString().Utf8Value());
        }
        std::vector<const char*> cmd;
        cmd.reserve(owned.size() + 1);
        for (auto& value : owned) cmd.push_back(value.c_str());
        cmd.push_back(nullptr);
        return Bool(env, mpv_command(mpv_, cmd.data()) >= 0);
    }

    Napi::Value GetTime(const Napi::CallbackInfo& info) {
        std::lock_guard<std::mutex> lock(mu_);
        return Napi::Number::New(info.Env(), timePos_);
    }

    Napi::Value State(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        std::lock_guard<std::mutex> lock(mu_);
        Napi::Object out = Napi::Object::New(env);
        out.Set("time", Napi::Number::New(env, timePos_));
        out.Set("duration", Napi::Number::New(env, duration_));
        out.Set("paused", Napi::Boolean::New(env, paused_));
        out.Set("idle", Napi::Boolean::New(env, idle_));
        out.Set("eof", Napi::Boolean::New(env, eof_));
        out.Set("loaded", Napi::Boolean::New(env, loaded_));
        out.Set("endReason", Napi::Number::New(env, endReason_));
        out.Set("endError", Napi::String::New(env, endError_));
        out.Set("error", Napi::String::New(env, lastError_));
        return out;
    }

    Napi::Value GetProperty(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        if (!mpv_ || info.Length() < 1) return env.Null();
        std::string name = info[0].As<Napi::String>().Utf8Value();
        char* value = mpv_get_property_string(mpv_, name.c_str());
        if (!value) return env.Null();
        Napi::Value out = Napi::String::New(env, value);
        mpv_free(value);
        return out;
    }

    Napi::Value SetProperty(const Napi::CallbackInfo& info) {
        Napi::Env env = info.Env();
        if (!mpv_ || info.Length() < 2) return Bool(env, false);
        std::string name = info[0].As<Napi::String>().Utf8Value();
        std::string value = info[1].As<Napi::String>().Utf8Value();
        return Bool(env, mpv_set_property_string(mpv_, name.c_str(), value.c_str()) >= 0);
    }

    Napi::Value DestroyMethod(const Napi::CallbackInfo& info) {
        Destroy();
        return info.Env().Undefined();
    }
};

static Napi::Object InitAll(Napi::Env env, Napi::Object exports) {
    return MpvPlayer::Init(env, exports);
}

NODE_API_MODULE(xuper_mpv, InitAll)
