# Licensing register

Checked on 30 December 2026. This is an engineering summary, not legal advice. Have a lawyer confirm it before release.

| Component | Terms | Effect on us | Used now |
|---|---|---|---|
| JUCE 9.0.7 | AGPLv3 **or** JUCE 9 licence: Starter free up to $20,000 yearly revenue or funding; Indie $40 per user per month or $800 once, up to $300,000; Pro $175 per user per month or $3,500 once | A closed-source product needs a JUCE licence tier. Ask counsel about sections 1.12 (products that create products) and 2.2 (combining with other frameworks) | Yes |
| VST 3 SDK 3.8+ | MIT | Free to host. The VST name and logo have usage rules | No |
| ASIO SDK | GPLv3, or Steinberg's royalty-free proprietary agreement | A closed-source Windows build with ASIO needs the signed agreement | No, off |
| Verovio | LGPL-3.0 | Allowed in closed products; our changes to it must be published. iOS needs an opinion. Not needed: the app engraves by itself | No |
| Bravura music font | SIL Open Font License 1.1, copyright Steinberg Media Technologies GmbH | May be embedded and sold with the app; the licence text goes with it (`resources/fonts/OFL.txt`) | Yes |
| Photograph of a grand piano (`resources/images`) | Supplied by the project owner; confirm who took it and that it may be published | Shown as the background | Yes |
| Audiveris (score recognition) | AGPLv3, Java | Cannot be built into a closed-source product; at most a separate program the user installs | No |
| Matchmaker (score following) | Open source; exact licence not checked | Research comparison only | No |
| ONNX Runtime | MIT (from memory; confirm when it is added) | None expected | No |
| nlohmann/json 3.12.0 | MIT | Include the notice | Yes |
| doctest 2.5.0 | MIT | Tests only, not shipped | Yes |
| Salamander Grand Piano V3 by Alexander Holm (piano recordings) | CC BY 3.0 | Commercial use allowed; the credit must be shown. It is in the Piano panel and in `resources/piano/README.md` | Yes |
| dr_flac | Public domain or MIT-0 | None | Yes |
| Demo piece *Evening Waltz* | Written for this project | None | Yes |

## Training data

| Dataset | Terms | Shippable model? |
|---|---|---|
| MAESTRO | CC BY-NC-SA 4.0 | **No** |
| ATEPP | Repository says CC BY 4.0; transcribed from commercial recordings; no non-infringement warranty | **Not without legal clearance** |
| PianoCoRe | CC BY-NC-SA | **No** |
| Aria-MIDI, GiantMIDI-Piano, PiJAMA | Transcribed from recordings; licences not yet checked | **Assume no** |
| Own commissioned recordings | Contract must cover training, derived models and commercial use | **Yes** |

## Sources
- https://juce.com/legal/juce-9-licence/
- https://steinbergmedia.github.io/vst3_dev_portal/pages/VST+3+Licensing/VST3+License
- https://forums.steinberg.net/t/asio-sdk-proprietary-licensing-faq/1044024
- https://book.verovio.org/introduction/licensing.html
- https://magenta.tensorflow.org/datasets/maestro and the mirdata MAESTRO loader (licence text)
- https://github.com/BetsyTang/ATEPP (README and disclaimer.md)
- https://github.com/ilya16/PianoCoRe
- https://github.com/sfzinstruments/SalamanderGrandPiano (LICENSE)
