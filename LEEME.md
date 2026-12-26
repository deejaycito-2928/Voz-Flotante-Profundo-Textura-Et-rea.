# Voz Flotante Profundo – Textura Etérea

## Compilar (Windows 10/11 x64)
Instala Visual Studio 2022 ("Desarrollo para el escritorio con C++"), CMake 3.22+ y Git. En esta carpeta:

    cmake -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release

Resultado: `build\VozFlotante_artefacts\Release\VST3\Voz Flotante Profundo.vst3`

Sin Visual Studio: sube la carpeta (incluida `.github`) a un repositorio de GitHub, abre Actions > VST3 Windows y descarga el artefacto.

## Instalar
Copia la carpeta `.vst3` completa en `C:\Program Files\Common Files\VST3\` y vuelve a buscar plugins en el DAW.

## Prueba en el DAW
Cárgalo en una pista de voz (REAPER, por ejemplo), comprueba sonido, automatización, guardar y reabrir el proyecto, y 44.1/48/96 kHz.

## Decisiones técnicas
- Capas "invertidas": voz al revés por granos solapados (0,35 y 0,55 s), porque en tiempo real no se puede invertir audio aún no recibido.
- Microvariación de tono: retardo modulado.
- Limitador de pico sin anticipación (techo -0,3 dBFS), latencia cero. No es un limitador "true peak".
- Las capas, delay y echo parten de la voz en mono; la imagen estéreo se crea con paneo, tiempos distintos y reverb.
- Adobe Audition 3.0 no carga VST3 (solo VST2/DirectX). Usa un DAW con VST3 o un puente VST3 a VST2.
- JUCE se distribuye bajo AGPLv3 o licencia comercial: revísalo antes de vender o distribuir.
