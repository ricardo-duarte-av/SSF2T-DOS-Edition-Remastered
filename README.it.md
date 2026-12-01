# SSF2T DOS Edition Remastered

**La dimenticata versione PC CD-ROM di *Super Street Fighter II Turbo* (Eurocom / GameTek, 1995), nativa su Windows moderno e su Linux. Niente DOSBox e nessun compromesso: suona la sua colonna sonora esclusiva su CD, e in più hai gamepad, filtri CRT, cornici e un menu impostazioni completo.**

*[Read in English](README.md)*

![Schermata del titolo con filtro CRT e cornice di esempio](docs/screenshots/title.png)

## Perché questa versione merita di sopravvivere

La conversione DOS del 1995 è una delle versioni più particolari di *Super Street Fighter II Turbo*, e una delle più facili da perdere:

* **🎵 Una colonna sonora che non trovi da nessun'altra parte.** L'edizione CD-ROM ha musiche arrangiate apposta, su tracce audio CD. Non ci sono nell'arcade originale, né nella versione floppy (che usa la MIDI), né in nessuna raccolta successiva. Per molti è una delle migliori colonne sonore che *Super Turbo* abbia mai avuto.
* **🥊 Sprite giganti.** Alla risoluzione DOS di 320×200 i lottatori occupano molto più schermo che nelle altre versioni, e gli scontri risultano più "addosso".
* **🎨 Palette tutte sue.** Diverse scelte di colore sono diverse dall'originale e danno alla conversione un tocco unico.

Farlo girare oggi è un'impresa: extender DOS, controllo del CD, configurazione della Sound Blaster, audio CD che gli emulatori spesso gestiscono male, e un bug di velocità nella schermata opzioni che c'è dal 1995. **Questo progetto rende di nuovo giocabile il disco originale con un clic, e lo preserva.** Il codice e i dati del gioco sono usati così come sono: quello che vedi e senti è la versione del 1995.

## Cosa aggiunge il remaster

![Il menu impostazioni (F1)](docs/screenshots/settings_menu.png)

* **⚙️ Menu impostazioni in gioco (F1 o Back + Start)**, usabile da tastiera o pad, con il gioco in pausa
* **📺 Video moderno**: Direct3D 11, finestra o schermo intero senza bordi (Alt + Invio), 4:3 / multipli interi / adatta, filtri **Nitido, Morbido, Scanline e CRT** (curvatura, maschera dei fosfori, bagliore, vignettatura)
* **🖼️ Artwork e cornici**: metti qualsiasi PNG/JPG nella cartella `artwork`. Le immagini opache riempiono i lati, le cornici trasparenti vanno sopra il gioco, con dimensione regolabile. È inclusa una cornice originale di esempio.
* **🎮 Gamepad**: XInput (Xbox e compatibili) per due giocatori, tasti rimappabili, croce e stick, funziona anche nei menu del gioco
* **🎵 La colonna sonora del CD**, letta dalla tua immagine del disco e mixata con gli effetti originali, con volumi separati
* **👹 Scorciatoie per Akuma e per i personaggi Super**: il boss segreto, o la vecchia versione "Super" di qualsiasi lottatore, tenendo premuto un tasto, senza codice (facoltative)
* **📜 Pannelli delle mosse**: ai lati del gioco Super Combo, mosse speciali e consigli del tuo personaggio, che cambiano col cursore nella selezione
* **🎵 Correzione della musica accelerata**: la musica veloce "vicino al KO" non si trascina più nei round successivi (un bug del gioco del 1995)
* **🌍 Multilingua**: italiano, inglese, portoghese, spagnolo (menu e setup)
* **💿 Setup con un clic** da quasi ogni immagine (CUE/BIN, MDS/MDF, CCD/IMG, NRG, ISO + tracce MP3/OGG/FLAC/WAV), oppure da un'installazione esistente, **con le patch ufficiali 1.5 / 1.6 applicate in automatico**
* **📁 Completamente portatile**: una cartella sola, solo percorsi relativi. Rinominala, spostala, mettila su una chiavetta.
* **🐞 Correzioni**: niente più bug di velocità della schermata opzioni grazie al limitatore di frame; screenshot con F12

Il codice del gioco non è modificato e il progetto non contiene nessun file del gioco: **serve il tuo CD originale**.

## Avvio rapido

1. Scarica `ssf2t.zip` dalla pagina [Releases](../../releases) (oppure [compilalo](#compilare)) ed estrailo in una cartella qualsiasi.
2. Avvia **`ssf2t.exe`**: al primo avvio il setup chiede **l'immagine del tuo disco**.
3. Aspetta qualche secondo (estrazione dei file e conversione delle tracce audio) e gioca.

Per rifare il setup: `ssf2t.exe --setup`, oppure cancella la cartella `game`.

### Linux

C'è anche una versione nativa per Linux, in un solo AppImage, con le stesse funzioni. Niente Wine, niente Proton, nessuna libreria a 32 bit.

1. Scarica `SSF2T-x86_64.AppImage` dalla pagina [Releases](../../releases).
2. `chmod +x SSF2T-x86_64.AppImage` e avvialo. Il setup chiede l'immagine del disco, come su Windows.

Tutto ciò che crea il setup, le impostazioni e le cartelle `patches` e `artwork` stanno in **`ssf2t-data` accanto all'AppImage**. Come gamepad va bene qualsiasi controller riconosciuto da SDL. Dettagli, requisiti e funzionamento: **[docs/LINUX.md](docs/LINUX.md)** (in inglese).

### Immagini supportate

| Formato | Note |
|---|---|
| **.cue + .bin** | un solo file o un file per traccia. Le tracce possono anche essere **WAV, MP3, OGG o FLAC** |
| **.mds + .mdf** | Alcohol 120% |
| **.ccd + .img** (+ .sub) | CloneCD |
| **.nrg** | Nero (v1 e v2, DAO e TAO) |
| **.iso + file audio** | ISO della traccia dati con le tracce audio accanto (WAV/MP3/OGG/FLAC). Il nome può essere qualsiasi, purché contenga il numero della traccia (`Track 02.mp3`, `SF2 - 02.flac`…) |
| **.bin / .img senza cue** | solo traccia dati: il gioco funziona, ma senza musica |

Serve la **versione CD**, quella con la colonna sonora audio. La versione floppy usa la MIDI e non è supportata.

**Hai già una cartella con il gioco installato?** Premi Annulla nella scelta del file: il setup propone di copiare un'installazione esistente (anche già aggiornata alla **1.6**) e poi chiede l'immagine del disco da cui prendere la musica.

### Versioni del gioco supportate

| Versione | `SF2TURBO.EXE` | |
|---|---|---|
| 1.0, CD originale (US) | 1.900.544 byte, CRC32 `bf996840` | installata dal disco dal setup |
| 1.5, patch ufficiale US | 1.908.736 byte, CRC32 `8720f0dc` | 1.0 + patch 1.5 |
| 1.6, patch ufficiale | 1.818.624 byte, CRC32 `e656242b` | 1.5 + patch 1.6: **consigliata** |

### Patch ufficiali: la cartella `patches`

La versione 1.0 ha dei bug che le patch ufficiali correggono, compresi quelli di Akuma. La 1.5 aggiunge anche le musiche MIDI, il setup delle schede audio e altro. Metti le patch in una cartella **`patches`** accanto a `ssf2t.exe`, così come le hai scaricate. Si trovano gratis su [PCGamingWiki](https://www.pcgamingwiki.com/wiki/Super_Street_Fighter_II_Turbo). Il setup le applica da solo, nell'ordine giusto:

```
ssf2t\
  patches\
    ssf2t.zip                  1.0 -> 1.5 (US)
    SF2TUSC6.ZIP               1.5 -> 1.6
    pat-01643-ssf2tukc5.7z     1.0 -> 1.5 (UK)
    pat-01643-ssf2tukc6.7z     1.5 -> 1.6
```

* Legge `.zip`, `.7z`, `.exe` autoestraenti e file `PATCH.RTP`, anche archivi dentro altri archivi.
* Ogni patch contiene i checksum dei file da cui parte. Il loader sceglie solo quelle adatte ai tuoi file e le applica in catena (1.0 → 1.5 → 1.6). Le altre le salta senza toccare niente, e una patch si applica tutta o per niente.
* Le patch aggiunte dopo vengono applicate al successivo avvio, senza rifare il setup. `ssf2t.log` dice cosa è stato applicato.
* Le patch le legge il lettore RTPatch del loader, e il risultato è identico, byte per byte, a quello del `PATCH.EXE` originale per DOS.

La patch 1.5 UK è per il disco inglese. Finora è stato provato solo il disco US: se hai un disco UK e non viene riconosciuto, apri una segnalazione con dimensione e CRC mostrati nel messaggio.

## Cartelle e portabilità

Tutto sta accanto a `ssf2t.exe` e il loader usa solo **percorsi relativi**: puoi **rinominare o spostare la cartella**, metterla su una chiavetta o su un altro PC, e continua a funzionare.

```
ssf2t\
  ssf2t.exe        il loader
  ssf2t.ini        le tue impostazioni
  ssf2t.log        registro dell'ultimo avvio (utile per segnalare problemi)
  artwork\         cornici / sfondi (PNG, JPG, BMP)
  screenshots\     screenshot (F12)
  game\            creata dal setup: i file del gioco (qui anche i record)
  cd\              creata dal setup: ciò che il gioco vede sul "CD" (unità Q:)
  audio\           creata dal setup: un WAV per traccia audio + disc.txt
```

`game`, `cd` e `audio` sono ricavati dal tuo disco: non condividerli.

## Comandi

| Tasto | Azione |
|---|---|
| **F1**, oppure **Back + Start** sul pad | menu impostazioni (il gioco va in pausa) |
| **Alt + Invio** | finestra / schermo intero senza bordi |
| **F12** | screenshot |

**Gamepad** (XInput: Xbox 360 / One / Series e compatibili). Il controller 1 è il giocatore 1, il 2 è il giocatore 2. Croce o stick sinistro per muoversi; di default **X Y RB** sono i pugni e **A B RT** i calci. **Start** = Invio, **Back** = Esc. Il pad funziona anche nei menu del gioco. Nelle opzioni del gioco lascia i controlli su **tastiera**.

## Segreti della versione PC

I codici originali funzionano, da tastiera o da pad:

* **Giocare con Akuma**: nella selezione dei personaggi tieni il cursore circa 2 secondi su **Ryu → T. Hawk → Guile → Cammy → Ryu**, poi premi **pugno debole**. Non perdere tempo tra una tappa e l'altra: la selezione ha un tempo limite.
  **Scorciatoia:** imposta *F1 → Gioco → Akuma* su *Back/Tab + pugno debole*. Poi metti il cursore su Ryu, tieni premuto **Back** sul pad (o **Tab** sulla tastiera) e premi pugno debole. Il loader completa per te il codice del gioco, quindi funziona esattamente come l'originale.
* **Versione "Super" (vecchia) di un personaggio**: scegli col pugno debole, inserisci subito il codice a 4 direzioni del personaggio, poi di nuovo pugno debole. Per esempio, Ryu è Destra, Destra, Destra, Sinistra. Hai circa un secondo.
  **Scorciatoia:** imposta *F1 → Gioco → Personaggi Super* su *Tieni Start/Backspace*. Poi tieni premuto **Start** sul pad (o **Backspace** sulla tastiera) mentre scegli il personaggio con un pulsante qualsiasi. Il loader inserisce per te il codice del gioco per quel personaggio, quindi funziona come l'originale (si risente il nome del personaggio). Le versioni Super non hanno la Super Combo.
* **Colori**: ogni pulsante di pugno e calcio dà un colore diverso. Tenere premuti uno o due pulsanti mentre scegli ne dà altri due.

## Menu impostazioni (F1)

* **Video**: finestra/schermo intero, proporzioni (4:3, 4:3 a multipli interi, adatta), filtro (**Nitido**, **Morbido**, **Scanline**, **CRT**), intensità scanline, curvatura, maschera dei fosfori, bagliore, vignettatura
* **Artwork**: immagine dalla cartella `artwork`, adattamento, dimensione del gioco (per allinearlo alla finestra di una cornice), **pannelli delle mosse** (no, giocatore 1, giocatore 2), apri cartella

  **Pannelli delle mosse.** Se ai lati c'è spazio (schermo 16:9 con il gioco in 4:3), il loader disegna due pannelli per il personaggio del giocatore 1 (o 2): consigli a sinistra, Super Combo e mosse speciali a destra. Seguono il cursore nella selezione e restano durante l'incontro, anche sopra l'artwork. Il testo resta sempre dentro il suo pannello (se serve il carattere si rimpicciolisce), su fondo scuro, quindi si legge sopra qualunque cornice. La cornice di esempio `example_panels.png` ha i due riquadri esattamente dove vanno i pannelli (colori ispirati agli artwork del gioco, nessuna immagine originale). Le direzioni sono per un giocatore rivolto a destra; `[←]` vuol dire tieni premuto circa 2 secondi (carica). Servono Direct3D (non il ripiego GDI).
* **Audio**: volume musica ed effetti
* **Gioco**: **lingua** (English, Italiano, Português, Español), limitatore di frame, **scorciatoia per Akuma**, **scorciatoia per i personaggi Super**
* **Pad giocatore 1 / 2**: i sei colpi si assegnano a qualsiasi pulsante

La lingua parte da quella di Windows e si cambia dal menu; la usa anche il setup.

### Artwork e cornici
Un'**immagine opaca** viene disegnata ai lati del gioco. Un **PNG con trasparenza** (cornice con lo "schermo" trasparente) va **sopra** il gioco: se il foro è più piccolo, riduci *Dimensione gioco*. Vanno bene le cornici 16:9 di MAME/RetroArch con schermo 4:3. Sono inclusi due esempi originali (`example_cabinet.png` ed `example_panels.png`, fatto per i pannelli delle mosse); nessuna cornice di terzi viene inclusa o scaricata.

## Riga di comando

| Opzione | Effetto |
|---|---|
| `--setup [immagine o cartella]` | rifà il setup (con il percorso, senza finestre di scelta) |
| `NOSOUND`, `NOSFX`, `NOLEVELSFX` | passati al gioco |

## Come funziona

`ssf2t.exe` non emula un PC: carica l'eseguibile originale a 32 bit (`SF2TURBO.EXE`, programma Borland DPMI32) in un normale processo Windows e sostituisce l'hardware DOS: video Direct3D 11, timer e tastiera emulati, mixer al posto dei driver HMI, unità CD virtuale per la musica, gamepad XInput. Su Linux lo stesso codice gira in un processo di gioco a 32 bit, accanto a una finestra SDL3/OpenGL a 64 bit: vedi [docs/LINUX.md](docs/LINUX.md). Dettagli in [docs/TECHNICAL.md](docs/TECHNICAL.md) (in inglese).

## Compilare

Serve GCC MinGW-w64 **a 32 bit** (i686): il gioco è un programma a 32 bit caricato nel processo del loader. Gira comunque su Windows a 64 bit.

```sh
sudo apt install gcc-mingw-w64-i686 make    # Linux
make                                        # -> ssf2t.exe
make dist                                   # -> dist/ssf2t.zip
# Windows: MSYS2, shell "MINGW32": pacman -S mingw-w64-i686-gcc make ; make CC=gcc
```

**Versione nativa Linux**: `make linux` oppure `make appimage` (servono `gcc-multilib`, `cmake` e gli header per compilare SDL3, elencati in [docs/LINUX.md](docs/LINUX.md)).

## Problemi comuni

* **"Versione di SF2TURBO.EXE sconosciuta"**: non è uno dei due eseguibili supportati.
* **Niente musica**: l'immagine non aveva tracce audio. Rifai `ssf2t.exe --setup` con un'immagine completa.
* **Il gioco dice che manca il CD**: la cartella `cd` manca. Rifai il setup.
* Per tutto il resto guarda `ssf2t.log`.

## Resta aggiornato

Le nuove versioni escono nella pagina [Releases](../../releases). Per essere avvisato in automatico, aggiungi questo progetto a **[KZ Release Tracker](https://github.com/kingpinzero/kz-release-tracker)**: una piccola app portatile per Windows, dello stesso autore, che segue l'ultima release dei progetti che ti interessano (GitHub, GitLab, Codeberg, Gitea/Forgejo) e ti avvisa quando ne esce una nuova. Senza account né token.

## Altri progetti dello stesso autore

* **[KZ Release Tracker](https://github.com/kingpinzero/kz-release-tracker)**: un unico posto per seguire le release di tutti i tuoi port, recompilazioni, emulatori e strumenti.
* **[TOTO: Prism Arts Rally Collection](https://github.com/kingpinzero/TOTO)**: ricompilazione statica di *Rally de Africa* e *Rally de Europe* (PlayStation) per Windows, con widescreen nativo, precisione PGXP e distanza visiva estesa.

## Note legali

Il progetto **non contiene parti del gioco** e non aiuta a procurarselo: è uno strato di compatibilità per chi possiede il disco originale. *Super Street Fighter II Turbo* © Capcom; versione PC sviluppata da Eurocom e pubblicata da GameTek. Il progetto non è affiliato né approvato da nessuno di loro.

Licenza MIT ([LICENSE](LICENSE)); componenti di terzi in [THIRD_PARTY.md](THIRD_PARTY.md).
