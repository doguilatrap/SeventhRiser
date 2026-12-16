# SeventhRiser

Plugin VST3 per FL Studio che crea un **reverse vocal riser** partendo dalla voce.
Fa in automatico il procedimento manuale: prendi la primissima parte della voce, la inverti,
aggiungi un riverbero con decay alto, consolidi lasciando la coda (*leave remainder*), inverti di nuovo
e metti il risultato a tempo con la take originale.

## Come si usa

1. Metti SeventhRiser sul canale del mixer che contiene la voce.
2. Premi **REC**: il plugin e in attesa (ARMED).
3. Fai partire FL Studio poco prima della voce. La cattura parte al **primo suono** e dura **CAPTURE** secondi.
4. Il plugin costruisce il riser da solo (BUILD): clip invertita, riverbero lungo con coda, inversione.
5. **PLAY** per ascoltarlo (si somma alla voce che passa nel canale).
6. **SAVE WAV** salva il file, **DRAG WAV** (tieni premuto e trascina) lo porta nel playlist.
7. Posiziona l'**inizio del file LENGTH battute prima dell'inizio della voce**: la linea viola VOCAL nel plugin
   mostra dove la voce entra nel file. Cosi il riser e a tempo con la take.

Se cambi una manopola, il riser si ricostruisce da solo.
Con **AUTO START** il riser parte quando premi play in FL Studio: utile per sentirlo insieme alla voce.

## Controlli

| Controllo | Cosa fa |
|---|---|
| CAPTURE | quanti secondi di voce catturare dal primo suono |
| LENGTH | durata della salita in battute (la coda del riverbero), usa il BPM del DAW |
| DECAY | durata del riverbero (piu alto = coda piu lunga) |
| DAMP | smorza gli alti (piu alto = piu scuro) |
| WIDTH | larghezza stereo del riverbero |
| STUTTER | quanto la salita viene tagliata a tempo (0 = spento); il ritmo accelera verso la voce |
| S. RATE | divisione piu veloce dello stutter: 1/8, 1/16 o 1/32 |
| OUTPUT | volume del riser |

## Compilare

Servono CMake 3.22+ e un compilatore C++17. JUCE viene scaricato in automatico.

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Il plugin si trova in `build/SeventhRiser_artefacts/Release/VST3/SeventhRiser.vst3`.
Su GitHub la build parte da sola (tab **Actions**) e l'`.vst3` si scarica dagli *Artifacts*.

## Limiti della versione 0.2

- La clip catturata non viene salvata nel progetto: salva il WAV.
- Il trascinamento diretto nel playlist (DRAG WAV) puo non funzionare con tutte le versioni di FL Studio: usa SAVE WAV.
- Clip massima 8 secondi, coda massima 12 secondi.

## Licenza

JUCE e distribuito con licenza AGPLv3 o commerciale. Scegli la licenza del tuo repository di conseguenza.
