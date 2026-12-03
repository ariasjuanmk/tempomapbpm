# Cómo instalar TempoMap BPM

*by Juan Simón Arias*

Es gratis y no tiene instalador: solo hay que copiar el plugin a la carpeta correcta.
Como no está firmado con una cuenta paga de Apple o Microsoft, la compu puede avisar que
es de un "desarrollador no identificado". Es normal; abajo está cómo seguir.

## Windows

1. Descomprimí el .zip.
2. Copiá la carpeta **TempoMap BPM.vst3** a:
   `C:\Program Files\Common Files\VST3`
3. Abrí tu DAW y hacé que vuelva a buscar plugins.

`TempoMap BPM.exe` es la versión que funciona sin DAW (opcional). Si Windows muestra
"Windows protegió tu PC", tocá **Más información → Ejecutar de todas formas**.

## Mac

1. Descomprimí el .zip.
2. Copiá:
   - **TempoMap BPM.vst3** a `Tu usuario/Librería/Audio/Plug-Ins/VST3`
   - **TempoMap BPM.component** (para Logic y GarageBand) a `Tu usuario/Librería/Audio/Plug-Ins/Components`

   (La carpeta Librería está oculta: en el Finder, menú **Ir → Ir a la carpeta…** y escribí `~/Library/Audio/Plug-Ins`.)
3. Abrí la app **Terminal** y pegá estas dos líneas (sacan la marca de "descargado de internet"):

   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"TempoMap BPM.vst3"
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"TempoMap BPM.component"
   ```
4. Abrí tu DAW y hacé que vuelva a buscar plugins. En Logic, si no aparece, cerrá Logic,
   abrilo de nuevo y fijate en **Ajustes → Plug-in Manager**.

Para la app independiente (**TempoMap BPM.app**): abrila una vez, cuando aparezca el aviso
andá a **Ajustes del Sistema → Privacidad y seguridad** y tocá **Abrir igualmente**.

## Linux

Copiá **TempoMap BPM.vst3** a `~/.vst3/`.

---

# Cómo se usa

1. **Poné el plugin en la pista de la canción.**
2. **Capturá:** tocá **Capturar de la pista**, dale play al proyecto desde el principio de la
   canción y dejala sonar hasta el final. Después tocá **Terminar captura**.
   (También podés usar **Cargar archivo…** con un WAV, AIFF, FLAC o MP3.)
3. El plugin analiza solo y dibuja el **tempo map**. Si te parece que detectó el doble o la
   mitad del tempo, usá **÷2** o **×2**. Si sabés más o menos el BPM, ponelo en
   **BPM original** y tocá **Analizar**.
4. Activá **Clic en vivo** y reproducí: tiene que sonar un clic justo en cada pulso.
5. **Llevar al DAW:** arrastrá los recuadros directo al proyecto.
   - **Tempo map MIDI:** Studio One, Cubase, Logic, Reaper y FL Studio ofrecen pasar el tempo
     a la pista de tempo del proyecto. Soltalo al principio (compás 1).
   - **Clic (WAV):** un metrónomo que sigue la canción. Soltalo en el segundo 0 del proyecto.
   - Si tu DAW no acepta arrastrar desde plugins, un clic en el recuadro te muestra el archivo
     en la carpeta **Documentos/TempoMap BPM**.
6. **Convertir la canción:** poné el **BPM nuevo**, elegí si querés **Clavar a tempo fijo**
   (corrige todas las variaciones) y el modo (**Mantener el tono** o **Vinilo**), y tocá
   **Convertir y crear WAV**. Después arrastrá **Canción convertida** al proyecto.

Notas:
- La captura dura hasta 10 minutos.
- El proyecto guarda el tempo map (el clic en vivo sigue funcionando al reabrirlo), pero no el
  audio capturado: para convertir de nuevo, capturá o cargá la canción otra vez.
- Ableton Live no importa el tempo desde archivos MIDI; ahí usá el clic o la canción convertida.
