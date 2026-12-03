# TempoMap BPM

*by Juan Simón Arias*

Plugin VST3 / AU (y app independiente) que:

- **captura** la canción desde la pista del DAW (o la carga de un archivo),
- detecta cada pulso y arma el **tempo map** (aunque el tempo no sea exacto),
- hace sonar un **clic en vivo** que sigue ese tempo map,
- exporta el tempo map en **MIDI** y un **clic en WAV** para arrastrar al proyecto,
- **convierte la canción** a otro BPM (fijo o proporcional), manteniendo el tono o estilo vinilo.

Las instrucciones de instalación y de uso están en [INSTALAR.md](INSTALAR.md). Ese archivo va dentro de cada .zip.

---

## Conseguir el plugin compilado (gratis, sin instalar nada)

GitHub compila el plugin para Windows, Mac y Linux en sus servidores.

1. Creá una cuenta en github.com, si no tenés.
2. Creá un repositorio nuevo **público**, por ejemplo `TempoMapBPM` (en los públicos, la compilación es gratis).
3. Subí esta carpeta al repositorio. Lo más fácil es con **GitHub Desktop**: *File → Add local repository*,
   elegí la carpeta, *Publish repository*. Por terminal:

   ```
   cd TempoMapBPM
   git init -b main
   git add .
   git commit -m "Primera versión"
   git remote add origin https://github.com/TU_USUARIO/TempoMapBPM.git
   git push -u origin main
   ```

   Ojo: la carpeta `.github` está oculta en Mac y en Linux, y tiene que subirse (ahí está la receta de compilación).
   En el Finder, Cmd+Shift+. muestra las carpetas ocultas.
4. Andá a la pestaña **Actions** del repositorio: en unos 10–15 minutos aparecen los tres .zip
   (Windows, Mac, Linux) abajo de todo, en **Artifacts**.
5. **Para regalarlo con un link:** creá una versión con un tag. En GitHub: *Releases → Draft a new release*,
   *Choose a tag* → escribí `v0.1.0` → *Publish release*. Al terminar de compilar, los .zip aparecen en esa
   página de Releases, con un link que podés pasar.

Cada compilación también corre las pruebas de la parte de audio y valida el plugin con
[pluginval](https://github.com/Tracktion/pluginval).

## Compilar en tu compu (opcional)

Necesitás CMake 3.24 o más nuevo y:

- **Windows:** Visual Studio 2022 Community (gratis), con "Desarrollo para el escritorio con C++".
- **Mac:** las herramientas de Xcode (`xcode-select --install`).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

El plugin queda en `build/TempoMapBPM_artefacts/Release/`. La primera vez descarga JUCE y Signalsmith Stretch
(tarda unos minutos).

## Cómo está armado

| Archivo | Qué hace |
|---|---|
| `src/core/TempoAnalyzer.h` | Detecta pulsos: flujo espectral + seguimiento por programación dinámica. |
| `src/core/TimeMap.h` | Mapa de tiempo: tempo fijo (cada pulso a la grilla) o cambio proporcional. |
| `src/core/Renderer.h` | Render: Signalsmith Stretch (mantiene tono) o re-muestreo (vinilo). |
| `src/core/MidiTempoMap.h` | Archivo MIDI con un cambio de tempo por pulso y una pista de clic. |
| `src/core/Click.h` | El sonido del clic (en vivo y en WAV). |
| `src/PluginProcessor.*` | Captura con la posición del proyecto, clic en vivo, tareas en segundo plano, estado. |
| `src/PluginEditor.*` | La interfaz y los recuadros que se arrastran al DAW. |
| `tests/core_test.cpp` | Pruebas de la parte de audio con una batería sintética de tempo variable. |

Para cambiar el nombre del fabricante o los códigos del plugin, editá `juce_add_plugin` en `CMakeLists.txt`.

## Licencias

- **JUCE 8:** la licencia gratuita "Starter" permite distribuir el plugin, incluso cobrándolo, mientras los
  ingresos no pasen los 20.000 dólares por año. Regalándolo, no hay problema.
- **Signalsmith Stretch:** licencia MIT.
- **Este código:** es tuyo; elegí la licencia que quieras (por ejemplo MIT o GPL) si lo publicás.

## Para más adelante

- Versión **ARA2**: leer el clip directamente, sin capturar, y pasar el tempo map a la pista de tempo de Studio One
  arrastrando el clip.
- Editar pulsos a mano en el gráfico.
- Detectar el compás 1.
