# SeventhRiser

Plugin VST3 per FL Studio (e altri DAW) che trasforma una registrazione vocale in un **vocal riser**.
Interfaccia futuristica viola/blu, scritta in C++ con [JUCE](https://juce.com).

## Come si usa

1. Metti SeventhRiser su un canale del mixer di FL Studio.
2. Premi **REC**, fai suonare la parte vocale che vuoi (o la tua voce), premi di nuovo **REC** per fermare.
3. Premi **PLAY**: la clip viene riprodotta e trasformata, con tutti i moduli che salgono insieme fino al climax.
4. Con **AUTO START** attivo il riser parte da solo quando premi play nel DAW.
5. Per ottenere l'audio: registra l'uscita del canale (Edison, o rendering della traccia).

La clip dura al massimo 30 secondi e viene riprodotta alla velocita originale: la durata del riser e la durata della clip.

## Moduli (tutti guidati dalla salita del riser)

| Modulo | Cosa fa |
|---|---|
| Compressore | compressione in ingresso (COMP) |
| Pitch | la voce sale fino a +24 semitoni (PITCH) |
| De-esser | domina le "S" tagliente dopo il pitch (DE-ESS) |
| High-pass sweep | la voce si assottiglia mentre sale (HP SWEEP) |
| Stutter | tagli ritmici 1/4, 1/8, 1/16, 1/32 sincronizzati al BPM (STUTTER) |
| Delay ping-pong | ripetizioni sempre piu fitte e con feedback crescente (DELAY) |
| Reverb | sempre piu grande e luminoso (REVERB) |
| Stereo width | l'immagine si allarga (WIDTH) |

Altri controlli: **CURVE** (forma della salita), **TAIL** (coda dopo la fine della clip), **MIX**, **OUTPUT**.

## Compilare

Servono CMake 3.22+ e un compilatore C++17 (Visual Studio 2022 su Windows). JUCE viene scaricato in automatico.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Il plugin si trova in `build/SeventhRiser_artefacts/Release/VST3/SeventhRiser.vst3`.
Copialo in `C:\Program Files\Common Files\VST3`, poi in FL Studio:
*Options > Manage plugins > Find installed plugins*.

Su GitHub la build parte da sola (tab **Actions**) e l'`.vst3` si scarica dagli *Artifacts*.

## Limiti della versione 0.1

- La clip registrata **non viene salvata** nel progetto di FL Studio.
- Il pitch shifter e granulare: non preserva il formante.
- Nessun visualizzatore dello spettro (c'e la forma d'onda con playhead).
- UI a dimensione fissa (900x580).

## Licenza

JUCE e distribuito con licenza AGPLv3 o commerciale. Scegli la licenza del tuo repository di conseguenza.
