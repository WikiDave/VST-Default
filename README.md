# VST-Default

Eigen audioplugins (VST3), gebouwd met C++ en [JUCE](https://juce.com).

| Plugin | Wat het doet |
|---|---|
| Punch | Transient shaper: aanslag en staart van een geluid harder of zachter maken |
| Shift | Pitch shifter: toonhoogte en klankkleur (formanten) los van elkaar verschuiven, ook voor akkoorden (stand Music) |
| Tune | Autotune: trekt zang naar de noten van een toonladder, van subtiel tot robotachtig |

## Installeren

Download `VST3-Windows` of `VST3-macOS` bij de laatste geslaagde build onder **Actions**,
pak hem uit en zet de `.vst3`-bestanden in:

- Windows: `C:\Program Files\Common Files\VST3`
- macOS: `~/Library/Audio/Plug-Ins/VST3`

Laat FL Studio daarna opnieuw zoeken via **Options > Manage plugins > Find installed plugins**.

## Zelf bouwen

    cmake -B build
    cmake --build build --config Release --parallel
    ctest --test-dir build -C Release

## Licentie van JUCE

JUCE valt onder AGPLv3 of een JUCE-licentie. Kies er een voordat je plugins verspreidt.
