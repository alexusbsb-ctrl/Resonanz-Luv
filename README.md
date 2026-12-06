# Resonanz LUV — Physical Modeling Loudness Limiter (VST3 / Windows)

**Resonanz LUV** é um plugin VST3 de Loudness Limiter para DAWs com arquitetura DSP baseada em *physical modeling*, desenvolvido em C++20 + JUCE 8 e configurado exclusivamente para compilação no **Windows (x64)** via GitHub Actions.

## Controles e Layout

O painel segue o padrão clássico de loudness maximizer de masterização:

- **THRESHOLD (-30.0 a 0.0 dB)**: Medidores estéreo L/R de entrada + fader LCD central com reset de pico ao clicar nos visores inferiores.
- **LINK (◀|▶)**: Vincula *Threshold* e *Out Ceiling* para audição da atuação do limiter mantendo o ganho constante.
- **OUT CEILING (-30.0 a 0.0 dB)**: Medidores estéreo L/R de saída + fader LCD de teto máximo.
- **RELEASE (0.01 a 1000 ms) + ARC**: Fader logarítmico de 5 décadas + botão **ARC** (*Auto Release Control*) com modelo viscoelástico de duplo estágio.
- **ATTEN (0 a 30 dB)**: Medidor descendente de redução de ganho com visor de atenuação máxima (clique para resetar).
- **IDR (Increased Digital Resolution)**:
  - **QUANTIZE**: `Off`, `24 Bits`, `20 Bits`, `18 Bits`, `16 Bits`
  - **DITHER**: `None`, `Type1` (TPDF), `Type2` (HP-TPDF)
  - **SHAPING**: `None`, `Moderate`, `Normal`, `Ultra`

## Arquitetura DSP e Proteções

1. **Sanitização de Entrada**: Remove `NaN`, `±Inf` e *denormals* antes dos detectores.
2. **Physical Modeling Lookahead Limiter**:
   - Estimativa *true-peak* 4x por interpolação cúbica de Catmull-Rom.
   - Linha de *lookahead* de 1,5 ms reportada via PDC (`setLatencySamples`).
   - Atuador mola-massa-amortecedor + relaxação viscoelástica **ARC**.
   - Micro-saturação magnética suave proporcional à atenuação.
3. **IDR**: Quantização, dither estéreo descorrelacionado e *noise shaping* estável.
4. **Safety Limiter / Soft-to-Hard Clipper**: Estágio final dedicado impedindo qualquer overshoot acima do *Out Ceiling* ou `0.0 dBFS`.
5. **Proteção de Saída no `processBlock`**: `juce::ScopedNoDenormals` + MXCSR FTZ/DAZ + passagem obrigatória `DenormalNanGuard::sanitizeOutputBuffer` garantindo saída livre de *denormals*, `NaN` e `Inf`.

## Compilação Automática no GitHub (Somente Windows)

1. Suba o conteúdo desta pasta para um repositório no GitHub.
2. Acesse a aba **Actions** e execute o workflow **Build Resonanz LUV VST3 (Windows x64)** (ou faça um push na branch `main`).
3. Baixe o artefato **`Resonanz-LUV-Windows-VST3-x64`** e copie `Resonanz LUV.vst3` para:
   ```
   C:\Program Files\Common Files\VST3\
   ```

## Compilação Local no Windows (Opcional)

Requer Visual Studio 2022 (Desktop development with C++) e CMake 3.22+. O workflow do GitHub usa `windows-2022` para garantir o gerador do Visual Studio 2022:

```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target ResonanzLUV_VST3 ResonanzLuvDspTests --parallel
.\build\Release\ResonanzLuvDspTests.exe
```
