# UNIT 6

Six-voice analog-modelled polysynth plugin by **Transistor Labs** (VST3, AU and standalone).

![UNIT 6](Docs/UNIT-6.png)

* Six voices with sub oscillator, four-pole resonant low-pass filter, EG, MG and chorus, phase and ensemble effects
* Poly, unison, chord memory, hold and an arpeggiator that follows the DAW tempo
* 96 factory sounds in three sets, user sounds and favourites on the display

Macs with macOS 10.15 or later (Intel and Apple silicon), Windows 10 or later, Linux.

Store: https://ticcoross.gumroad.com/ · Contact: ticcoross@gmail.com

© 2026 Transistor Labs. All rights reserved. The display font VT323 is under the SIL Open Font License (`Resources/VT323-LICENSE.txt`). Built with [JUCE](https://juce.com).

## Building

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Tests: add `-DUNIT6_TESTS=ON` and run `UNIT6Tests`.
