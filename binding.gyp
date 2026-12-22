{
  "targets": [
    {
      "target_name": "xuper_mpv",
      "sources": [ "src/addon.cpp" ],
      "include_dirs": [
        "<!@(node -p \"require('node-addon-api').include\")",
        "third_party/include"
      ],
      "defines": [ "NAPI_DISABLE_CPP_EXCEPTIONS", "UNICODE", "_UNICODE", "WIN32_LEAN_AND_MEAN" ],
      "libraries": [ "<(module_root_dir)/third_party/lib/mpv.lib" ],
      "msvs_settings": {
        "VCCLCompilerTool": {
          "AdditionalOptions": [ "/std:c++17" ],
          "DebugInformationFormat": "0"
        },
        "VCLinkerTool": {
          "GenerateDebugInformation": "false"
        }
      }
    }
  ]
}
