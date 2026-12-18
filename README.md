# Resonanz Guitar — VST3 Physical Modeling Electric Guitar

**Resonanz Guitar** é um instrumento virtual **VST3** de guitarra elétrica construído em C++17 com JUCE 8 e síntese por **modelagem física** (Digital Waveguide / Karplus-Strong estendido), projetado para uso em DAWs no Windows (FL Studio, Ableton Live, Reaper, Cubase, Studio One, Bitwig).

## Recursos principais

### Presets de fábrica

O seletor **Preset**, ao lado das abas, oferece onze timbres, também disponíveis como programas na DAW:

1. **Default** — preserva a regulagem original de guitarra elétrica.
2. **Martin D-28 (inspirado)** — sustentação longa e regulagem mais encorpada.
3. **Martin D-18 (inspirado)** — ataque mais seco e timbre mais quente.
4. **Martin 000-28 (inspirado)** — regulagem suave para dedilhados.
5. **Taylor 814ce (inspirado)** — brilho e sustentação elevados.
6. **Taylor GS Mini (inspirado)** — ataque definido e decaimento mais curto.
7. **Fender Stratocaster (inspirado)** — single-coils vítreos, posição intermediária e sustentação equilibrada.
8. **Fender Telecaster (inspirado)** — captador da ponte, twang cortante e ataque muito brilhante.
9. **Fender Jazzmaster (inspirado)** — timbre quente e aberto, com decaimento mais curto.
10. **Fender Jaguar (inspirado)** — escala curta, ataque percussivo e sustentação curta.
11. **Fender Mustang (inspirado)** — médios encorpados e Drive mais presente.

São **aproximações artísticas usando o motor elétrico existente**, não reproduções exatas, modelos de caixa acústica medidos ou samples desses violões; não há afiliação com as marcas. Os cinco presets de violão usam Drive zero; os cinco presets Fender usam Drive acima de zero (modo elétrico, com captador, pré-amplificador e gabinete) e também são aproximações, sem afiliação com a Fender. A semelhança sonora ainda precisa ser avaliada por audição em uma DAW.

Cada seleção restaura os vinte parâmetros, incluindo o modo Poly e a proteção de saída. Depois de selecionar, é possível editar os controles normalmente. O projeto da DAW salva o preset escolhido **e os ajustes manuais**. A janela continua com 880 × 578 pixels.

### Interface compacta com abas

- **Instrumento**: braço de guitarra, acordes, palhetadas e teclado de piano.
- **Configurações**: todos os controles de modelagem física, timbre, strumming, arpejo e saída, incluindo os medidores do limiter.
- A janela passou de **880 × 936** para **880 × 578** pixels; não há mais configurações abaixo do teclado.
- Alternar abas não recria os controles nem a área tocável: os valores dos parâmetros e os acordes salvos continuam disponíveis. A entrada MIDI e o processamento de áudio permanecem inalterados.

### Nova versão 1.1 — área tocável integrada

- **Braço de guitarra com seis cordas tocáveis**: arraste o mouse na vertical para palhetar, clique nas casas para trocar a nota e use as teclas `1`–`6` para tocar cada corda.
- **Acordes prontos e digitados**: `Solta`, `Em`, `G`, `C`, `D`, `Am`, `E` e `A`, além do campo para digitar acordes como `F#m7`, `Bb`, `Csus4`, `Cadd9`, `G/B` e power chords (`5`). Os acordes digitados ficam disponíveis na lista **Salvos** até fechar o editor.
- **Palhetada para baixo e para cima**, com a barra de espaço como atalho para a palhetada para baixo.
- **Teclado de piano de E2 a E6**, tocável com clique ou arraste do mouse. A entrada MIDI da DAW continua funcionando normalmente, incluindo teclados controladores.
- **Retrigger por corda**: tocar novamente a mesma corda substitui sua vibração anterior sem cortar as demais cordas.

- **Physical Modeling de Guitarra Elétrica (`Source/DSP/PhysicalString.h`, `ElectricGuitarAmp.h`)**:
  - Linha de atraso fracionária com controle de posição da palheta (`Pick Position`), posição do captador magnético (`Pickup Position`), brilho (`Brightness`), sustentação (`Sustain`), amortecimento (`Damping`), rigidez de cordas de aço (`String Stiffness`) e abafamento de palma (`Palm Mute`).
  - Estágio de pré-amplificador elétrico com saturação assimétrica (`Drive`), controle passivo de `Tone` e modelagem sutil de gabinete 1x12.
- **Modos de Performance — Poly, Strumming e Arpeggio (`Source/DSP/StrumArpEngine.h`)**:
  - **Poly**: execução polifônica direta (até 12 vozes com voice stealing inteligente).
  - **Strum**: captura acordes MIDI e palheta corda a corda nas direções `Down`, `Up` ou `Alternate`, com controle de velocidade (`5 ms` a `90 ms`) e `Humanize`.
  - **Arpeggio**: arpejador sincronizado ao BPM da DAW (`1/4`, `1/8`, `1/8T`, `1/16`, `1/32`), padrões `Up`, `Down`, `Up-Down` e `Random`, 1 a 3 oitavas e `Gate`.
- **Segurança no `processBlock` (`Source/DSP/SafetyOutputStage.h`)**:
  - `juce::ScopedNoDenormals` para ativar flags FTZ/DAZ da CPU.
  - Sanitização amostra a amostra contra **NaN**, **+Inf/-Inf** e **denormals** (`< 1e-15`).
  - Filtro DC-blocker na saída e **Safety Limiter / Soft-Clipper** estéreo com teto configurável (`-6.0 dBFS` a `-0.1 dBFS`) e medidores em tempo real na interface.

## Compilação automática para Windows via GitHub Actions

O workflow `.github/workflows/build-windows.yml` está configurado **exclusivamente para Windows (`windows-latest`, Visual Studio 2022 x64)**:

1. Crie um repositório no GitHub e envie os arquivos deste projeto para a branch `main` (ou `master`).
2. Acesse a aba **Actions** no GitHub — o workflow **Build Resonanz Guitar VST3 (Windows Only)** será iniciado automaticamente (também pode ser disparado manualmente em *Run workflow*).
3. O pipeline baixa o JUCE `8.0.4` via CMake `FetchContent`, compila o `Resonanz Guitar.vst3` em modo `Release` com runtime MSVC estático (sem dependência externa de DLLs) e executa os testes unitários do motor DSP, do interpretador de acordes e dos presets.
4. Ao finalizar, baixe o artefato **`ResonanzGuitar-VST3-Windows-x64`** na página do workflow.

## Instalação na DAW (Windows)

1. Extraia o arquivo baixado do GitHub Actions.
2. Copie a pasta `Resonanz Guitar.vst3` para:
   ```
   C:\Program Files\Common Files\VST3\
   ```
3. Reescaneie os plugins na sua DAW e carregue **Resonanz Guitar** em uma faixa de instrumento MIDI.
