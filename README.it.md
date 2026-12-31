# Gordi and the Math Invaders Revived

*[Read in English](README.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![Il labirinto, il primo dei sei giochi](docs/screenshot.png)

**Gordi and the Math Invaders** (Compedia; in Italia *Gordi contro i numeri*), l'avventura che insegna l'aritmetica dando
la caccia ai virus dentro un computer, ora funziona su Windows 10 e 11 da una cartella. Questa è l'edizione inglese: testi
e voci sono in inglese.

Il programma originale resta intatto: questo progetto gli fornisce una propria `WING32.dll`, la vecchia libreria di
Windows con cui il gioco disegna, che Windows carica dalla cartella del gioco.

## Giocare

1. Scarica `Gordi-Revived.zip` dalla pagina [Releases](../../releases) ed estrailo.
2. Avvia `Gordi\Math.exe`.

Nessuna installazione, nessun CD, nessun diritto di amministratore. Salvataggi, impostazioni e log restano nella cartella
del gioco.

| Azione | Come |
| --- | --- |
| Tutto il gioco | il mouse, pulsante sinistro |
| Opzioni durante un gioco (salvare, audio, menu) | il pulsante verde rotondo in alto a destra |
| Saltare una scena, tornare indietro | Esc |
| Finestra o schermo intero | Alt+Invio |
| Filtro dell'immagine successivo | F6 |

*New game* è la storia, *Games* i sei giochi da soli con tre livelli ciascuno, *Learning* le lezioni. Il filmato alla fine
della storia non si può saltare: è così anche nell'originale. Il manuale, in inglese, è `Manual.rtf`.

## Che cosa sistema

- **Niente CD, niente installazione.** Il gioco cercava il suo disco in un lettore CD: qui trova i dati nella sua cartella.
- **WinG.** Il gioco richiede una libreria di Windows 3.1 che Windows oggi non ha. Il port ha la sua, su Direct3D 11.
- **Schermo.** L'immagine a 640x480 viene ingrandita a tutto il monitor nelle sue proporzioni, senza cambiare la
  risoluzione o i colori del desktop.
- **Filmato finale.** Lo riproduce il port, senza i vecchi codec video di Windows.

## Impostazioni

`GordiRevived.ini`, accanto al gioco (aprilo con il Blocco note):

| Sezione | Chiave | Valori (il primo è quello iniziale) | Effetto |
| --- | --- | --- | --- |
| `[display]` | `mode` | `borderless`, `window` | schermo intero o finestra |
| `[display]` | `filter` | `sharp`, `nearest`, `smooth`, `xbr`, `crt` | come si ingrandisce l'immagine |
| `[display]` | `aspect` | `4:3`, `stretch` | proporzioni originali o tutta la finestra |
| `[display]` | `integer_scale` | `0`, `1` | solo multipli interi di 640x480 |
| `[display]` | `window_scale` | `0`, un numero | finestra in percentuale di 640x480 (0 = la più grande possibile) |
| `[display]` | `vsync` | `0`, `1` | attende lo schermo |
| `[display]` | `renderer` | `d3d11`, `gdi` | come si disegna l'immagine |
| `[debug]` | `log_level` | `1`, `0`, `2` | `GordiRevived.log`: normale, spento, dettagliato |

## Compilare

Servono Python 3 (con `capstone` solo per gli strumenti di analisi), 7-Zip e Visual Studio 2022 con C++. Il gioco non è in
questo repository: `tools\build.py` legge un'immagine del CD originale (quella usata qui è di 370.305.024 byte, SHA-256
`db70c77634ff4b15e9fd97e3c9b6bf723bd934dd0094c53716c851ddcc495746`).

```
pwsh -File tools/make_dist.ps1 -Iso "percorso\del\disco.iso"
```

Crea `dist\Gordi\` e `dist\Gordi-Revived.zip`. Per lo sviluppo, `python tools\build.py` (con l'immagine in
`iso\gspcd0911a.iso`) crea `game\` e `build.bat` ci mette la DLL. Sorgenti, strumenti e prove automatiche sono descritti
nel [README inglese](README.md) e in `NOTES.md`.

## Licenza

Il codice di questo repository ha la [licenza MIT](LICENSE). Gordi and the Math Invaders e i suoi dati appartengono ai
rispettivi titolari dei diritti.

## Supporto

Questo progetto è gratuito. Se ti è utile, puoi [offrirmi un caffè su Ko-fi](https://ko-fi.com/xsauroxplayer).
