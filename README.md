# CineMast by Shaud Mighty — v0.1

A mixing and mastering station for stems exported from the Akai MPC Key 61,
built for Apple Music delivery (stereo + Spatial Audio / Dolby Atmos) through Symphonic.

## What v0.1 does
- **Stem Hub**: scans `Desktop\CineMast Stem Hub\Songs`. One subfolder per song; WAV/AIFF/FLAC stems.
  Stems are imported lined up from the start and converted to 48 kHz if needed.
- **Mixer**: per-track fader, balance, mute/solo, 3 plug-in inserts, low cut, 3-band EQ, compressor.
- **Master bus**: 3 plug-in inserts, look-ahead brickwall limiter (drive + ceiling), fader.
- **VST3 hosting**: run Dolby Atmos Composer Essential, Youlean Loudness Meter and other VST3 plug-ins inside CineMast.
- **Loudness meter** (ITU-R BS.1770-4): momentary, short-term, integrated, 4x-oversampled true peak.
- **Render Stereo Master**: 48 kHz / 24-bit WAV into `Masters\<Song>\<Song> - Stereo Master.wav`.
  *Auto-master* adjusts the limiter over a few passes to land near -14 LUFS with true peak under -1 dBTP.
- **Delivery Check**: checks a stereo WAV or Atmos ADM BWF against the Apple Music specs
  (48 kHz, 24-bit, ADM metadata, true peak, loudness, same length as the stereo master).
- **Sessions**: saved to `Sessions\<Song>.cinemast`, including plug-in settings.

## Keyboard
Space = play/stop, Home = back to start. Double-click any knob or fader to reset it.

## Atmos workflow (with Dolby Atmos Composer Essential, free from Fiedler Audio)
1. Install it as VST3 (`C:\Program Files\Common Files\VST3`), then click **Scan Plug-ins**.
2. Tick **Atmos mode** (CineMast's limiter is bypassed; the meter target becomes -18 LKFS).
3. Put **Dolby Atmos Beam Essential** on an insert of each track you want to place in 3D.
4. Put **Dolby Atmos Composer Essential** on a Master insert. Monitor the binaural render on headphones.
5. Export the ADM BWF from Composer Essential into `Masters\<Song>\`, the same length as the stereo master.
6. Run **Delivery Check** on the ADM file.

Apple Music rules to remember: built from real stems (not an upmixed stereo file), ADM BWF 48 kHz / 24-bit,
integrated loudness no higher than -18 LKFS, true peak no higher than -1 dBTP, nothing full-range in the LFE channel,
no extra silence at the end compared with the stereo master.

## Building
GitHub builds it automatically: every push to `main` runs `.github/workflows/build-windows.yml`
and publishes `CineMast-Windows.zip` on the repository's **Releases** page.

Local build (optional): install Visual Studio 2022 Community with "Desktop development with C++", then
```
cmake -B build -A x64
cmake --build build --config Release
```

## Licence note
CineMast is built on JUCE 8 (https://juce.com). Personal use is free; check JUCE's licence terms before selling CineMast.
