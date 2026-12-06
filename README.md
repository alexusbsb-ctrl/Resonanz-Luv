# Resonanz LUV — Physical Modeling Loudness Limiter (VST3)

Limiter de loudness com modelagem fisica (transformador com histerese, envelope opto/LDR e clipper de diodos Shockley), medicao EBU R128 (LUFS M/S/I), True Peak 4x, Auto LUV (ganho automatico para alvo LUFS) e clipper.

## Seguranca na saida do processBlock
- `ScopedNoDenormals` + flush de denormais manual
- Substituicao de NaN/Inf por 0
- Clipper suave de seguranca acima de -0.9 dBFS e limite rigido em 0 dBFS

## Compilacao (somente Windows, via GitHub)
1. Crie um repositorio no GitHub e envie esta pasta.
2. A Action `Build Windows VST3` roda automaticamente (ou em Actions > Run workflow).
3. Baixe o artefato `ResonanzLUV-VST3-Windows-x64` e copie `Resonanz LUV.vst3` para `C:\Program Files\Common Files\VST3`.

Local: `cmake -B build -G "Visual Studio 17 2022" -A x64 && cmake --build build --config Release`
