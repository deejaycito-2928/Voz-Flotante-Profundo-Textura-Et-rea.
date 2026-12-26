name: VST3
on: [push, workflow_dispatch]
jobs:
  build:
    runs-on: windows-2022
    steps:
      - uses: actions/checkout@v4
      - run: tar -xf VozFlotanteProfundo_codigo.zip
      - run: cmake -S VFP -B build -A x64
      - run: cmake --build build --config Release
      - uses: actions/upload-artifact@v4
        with:
          name: VozFlotante-VST3
          path: build/VozFlotante_artefacts/Release/VST3/
