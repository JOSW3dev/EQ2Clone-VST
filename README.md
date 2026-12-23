# EQ2Clone — Clon clean-room de Fruity Parametric EQ 2

Clon funcional desarrollado desde cero (sin copiar codigo, artwork ni
binarios de Image-Line) a partir del analisis estatico del plugin
original con Ghidra. Ver `../docs/19-eq2-clon.md` para el detalle del
analisis y las decisiones de implementacion.

## Lo que reproduce

- **7 bandas parametricas IIR** con los 8 tipos de filtro del original:
  Disabled, Low pass, Band pass, High pass, Notch, Low shelf, Peaking y
  High shelf.
- **Pendientes** Steep 8/6/4, 2, Gentle 4/6/8 (orders -3..+3) con las
  tablas de Q y offsets de frecuencia verificadas por decompilacion.
- **36 parametros**: gain, frecuencia (20 Hz-20 kHz, escala logaritmica
  20*1000^t), ancho de banda (0-100 %) por banda, tipo, pendiente y
  **Main Level** global (-18..+18 dB, aplicado antes de las bandas).
- **Oversampling 2x por defecto** (HQ) con resampler FIR de sinc,
  desactivable.
- **Suavizado de parametros** opcional (desactivado por defecto, como en
  el original).
- **UI**: grafico de respuesta con tokens de banda arrastrables
  (frecuencia/ganancia/rueda = ancho de banda), faders verticales de
  ganancia, knobs FREQ/BW por banda y selectores de tipo y pendiente.
- **Preset Default** verificado contra los `.fst` de FL Studio 2025.

## Build local

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

## GitHub Actions

Compila VST3 + Standalone en Windows (JUCE 7.0.12 via FetchContent).
Los artefactos se suben en la pestana Actions.

## Legal

No contiene binarios ni artwork de Image-Line. UI y codigo propios,
nombre distinto (EQ2Clone) para evitar conflictos de marca.
