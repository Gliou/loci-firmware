# LOCI + clavier USB-MIDI

*[English version: MIDI.md](MIDI.md)*

Créé le 2026-12-07 by GliouCNR©70
Modifié le 2026-12-07 by GliouCNR©70 — la LOCI donne le vrai nom du clavier à l'Oric
Modifié le 2026-12-09 by GliouCNR©70 — message NAME au lieu de NOM ; ce fichier s'appelait MIDI.md (le MIDI.md est maintenant en anglais)
Modifié le 2026-12-14 by GliouCNR©70 — accords de Sodiumlightbaby et de Mike Brown pour la distribution

Cette branche `midi` du firmware LOCI 0.3.1 permet de jouer sur un vrai Oric
avec un clavier USB-MIDI (Arturia KeyStep 32, Akai LPK25 Wireless, Yamaha
reface DX…) branché sur le port USB-C de la LOCI. Elle sert au programme
`clavier-midi` (dépôt Programmes-Oric).

## Ce que fait le firmware

- La LOCI imite déjà une ACIA 6551 en `$0380-$0383` (données, état,
  commande, contrôle). Avant, elle ne se reliait qu'à un modem USB (CDC).
- Si **aucun modem** n'est branché, elle se relie maintenant au **premier
  clavier USB-MIDI** trouvé (directement ou derrière un hub). Le modem garde
  la priorité.
- Clavier → Oric : les paquets USB-MIDI (4 octets) redeviennent un flux
  d'octets MIDI ordinaire, lu en `$0380` (bit 3 de `$0381` = octet reçu).
  Les SysEx passent (réponse à la demande d'identité).
- Oric → clavier : les octets écrits en `$0380` (bit 4 de `$0381` = prêt)
  sont regroupés en messages et envoyés en paquets USB-MIDI. Un clavier
  sans entrée MIDI les perd sans bloquer l'Oric.
- Comme pour le modem, rien ne passe tant que l'Oric n'a pas mis DTR
  (bit 0 de `$0382`). Le réglage des bauds est ignoré en MIDI.
- Seul le câble MIDI 0 du clavier est lu.
- Dans le moniteur de la LOCI, la commande `status` montre le clavier :
  `MIDI 1 in 1 out`.
- **Nom du clavier** (ajouté le 2026-12-07 by GliouCNR©70). Quand un clavier
  est monté, la LOCI lit ses chaînes USB « fabricant » et « produit ». Elle
  en fait un nom en majuscules de 29 lettres au plus (par exemple
  `AKAI LPK25 WIRELESS`), comme Logic l'affiche sur le Mac. Quand l'Oric
  envoie une demande d'identité (`F0 7E xx 06 01 F7`), la LOCI la transmet
  au clavier, comme avant. Elle glisse aussi dans le flux reçu
  `F0 7D 4E 41 4D 45 <nom> F7` (`7D` = usage non commercial, `NAME` en
  ASCII ; c'était `NOM` jusqu'au 2026-12-09).
  Elle attend pour cela d'être entre deux messages du clavier. Un programme
  qui ne connaît pas ce message l'ignore comme n'importe quel SysEx. La file
  de réception passe de 32 à 64 octets pour que le nom y tienne.

Fichiers changés : `src/mia/oric/acia.c`, `src/mia/main.c` (appel de
`midi_task()`), `src/mia/usb/midi.c|h` (nouveaux),
`src/mia/tusb_config.h`, `src/CMakeLists.txt`, et le pilote
`src/usb_midi_host/` (copie de github.com/rppicomidi/usb_midi_host, MIT).

## Les firmwares

| Fichier | Quoi |
|---|---|
| `ORIC/LOCI/loci-firmware-0.3.1-midi-name-20261214.uf2` | **à distribuer** : firmware MIDI avec le nom du clavier (`NAME`) et la ROM de diagnostic (379 392 octets) |
| `ORIC/LOCI/loci-firmware-0.3.1-midi-name-sansdiag-20261214.uf2` | le même, sans la ROM de diagnostic (346 112 octets) |
| `ORIC/LOCI/loci-firmware-0.3.1-midi-name-20261209.uf2` | le même que celui du 14, compilé le 9 (seules la date et l'heure de compilation diffèrent) |
| `ORIC/LOCI/loci-firmware-0.3.1-midi-nom-20261207.uf2` | ancien, message `NOM` : plus reconnu par clavier-midi |
| `ORIC/LOCI/loci-firmware-0.3.1-midi-20261207.uf2` | firmware MIDI sans le nom |
| `ORIC/LOCI/loci-firmware-0.3.1-0.3.0-20250427.uf2` | firmware d'origine, pour revenir en arrière |

Tous contiennent la même ROM LOCI 0.3.0 et gardent les réglages et
fichiers de la LOCI. Tous, sauf le `sansdiag`, contiennent aussi la ROM de
diagnostic de Mike Brown (V1.08k).

**Distribution (2026-12-14) :**
- Sodiumlightbaby, auteur de la LOCI et de sa ROM, est d'accord pour les
  forks et la distribution, ROM LOCI comprise.
- **Mike Brown**, auteur de la ROM de diagnostic (lancée en tenant le
  bouton de la LOCI appuyé), est d'accord pour qu'elle soit incluse, sans
  modification, à condition de donner le lien vers sa page d'origine, avec
  le projet, son code source et sa documentation :
  https://oric.signal11.org.uk/html/diagrom.htm

Le `.uf2` distribué est donc le complet,
`loci-firmware-0.3.1-midi-name-20261214.uf2`.

## Flasher la LOCI (d'après le manuel de la LOCI)

N'importe quel ordinateur convient (Mac, Windows, Linux) : flasher, c'est
seulement copier un fichier sur un disque. Ensuite, le clavier se branche
directement sur la LOCI, sans ordinateur (ajouté le 2026-12-14 by
GliouCNR©70).

1. Débrancher la LOCI de l'Oric et de tout appareil USB.
2. Brancher d'abord le câble USB-C sur l'ordinateur.
3. Tenir enfoncé le bouton **Firmware** de la LOCI (le bouton caché).
4. Brancher la LOCI au câble USB-C.
5. Relâcher le bouton : la LED de la LOCI est éteinte.
6. Un disque `RPI-RP2` apparaît sur l'ordinateur : y copier le `.uf2` voulu
   (glisser-déposer dans le Finder).
7. Quand la LED se rallume, c'est fini. Débrancher le câble et remettre la
   LOCI sur l'Oric.

## Revenir au firmware d'origine

Même procédure, en copiant
`loci-firmware-0.3.1-0.3.0-20250427.uf2` à l'étape 6.

## Utilisation pas à pas : la clé USB, puis le clavier

*Ajouté le 2026-12-09 by GliouCNR©70*

C'est la méthode de tous les essais sur le vrai Oric. Elle n'a pas besoin de
hub USB.

1. Copier `clavier-midi.tap` (ou `clavier-midi-c.tap`, la version C) sur
   une clé USB.
2. Brancher la clé sur le port USB-C de la LOCI (avec un adaptateur si la
   clé est en USB-A), sans clavier ni hub.
3. Allumer l'Oric, choisir la cassette dans le menu de la LOCI et la charger
   comme d'habitude. Le programme démarre tout seul.
4. Une fois le programme à l'écran, **retirer la clé**. Ne pas la retirer
   pendant le chargement.
5. **Brancher le clavier USB-MIDI** sur le même port de la LOCI. Son nom
   s'affiche en quelques secondes.
6. Jouer. ESC rend la main au BASIC ; `CALL#800` relance le programme, sans
   rien recharger.

### Pourquoi retirer la clé plutôt que prendre un hub

- **Le courant vient de l'Oric.** Le port USB-C de la LOCI n'a pas
  d'alimentation à lui : son 5 V vient de l'alimentation de l'Oric, par le
  port d'extension et la LOCI. Ce courant est limité.
- **Avec un hub non alimenté**, la clé, le hub et le clavier se partagent ce
  même courant. Un clavier gourmand (beaucoup de LED, un écran, une batterie
  à recharger…) en demande trop : la tension baisse, et les appareils USB se
  déconnectent ou ne sont pas reconnus. C'est ce qui est arrivé aux essais :
  avec un vieux hub, ça n'a marché qu'une fois, et la clé n'était pas
  toujours vue.
- **La clé ne sert qu'au chargement.** Une fois la cassette chargée, tout le
  programme est dans la mémoire de l'Oric : on peut retirer la clé et
  laisser tout le courant au clavier.
- **Le changement se fait sans rien relancer.** La LOCI voit un clavier
  branché ou retiré à tout moment, et le signale au programme (ligne DSR de
  l'ACIA) : son nom s'affiche dès qu'il est monté.
- **Pour garder clé et clavier ensemble** (par exemple pour la disquette
  `.dsk`), il faut un **hub alimenté** par son propre bloc secteur : c'est
  lui qui fournit le courant. Les hubs simples marchent mieux avec la LOCI
  que les hubs récents à beaucoup de ports.
- **Un clavier qui a sa propre alimentation** (bloc secteur ou piles, comme
  le reface DX) soulage aussi la LOCI.

## Brancher le clavier

- Le port USB-C de la LOCI est un port hôte USB 2.0 Full Speed. Il faut un
  adaptateur USB-C → USB-A, puis le câble USB du clavier.
- Clé USB **et** clavier en même temps : il faut un petit hub USB,
  alimenté de préférence (les hubs récents multi-ports marchent mal avec la
  LOCI, les simples marchent mieux). Sans hub : charger `clavier-midi.tap`
  depuis la clé, débrancher la clé et brancher le clavier une fois le
  programme lancé.
- Courant : sans hub alimenté, le clavier est alimenté par l'Oric à travers
  la LOCI. Le KeyStep 32 consomme peu ; le reface DX peut tourner sur son
  propre bloc ou ses piles.

## Essai

1. Lancer `clavier-midi` (disquette Sedoric ou `.tap`).
2. Brancher le clavier (avant ou après) : son nom doit s'afficher en
   quelques secondes (demande d'identité toutes les 2 s).
3. Jouer : 3 voix, roues Pitch et Mod, flèches pour le volume, ESC pour
   sortir.

## Essais sur le vrai Oric

Modifié le 2026-12-07 by GliouCNR©70 (les trois claviers marchent)

| Clavier | Résultat |
|---|---|
| Akai LPK25 Wireless | marche : `.tap` chargé depuis la clé, puis clavier branché seul sur la LOCI |
| Yamaha reface DX | marche, même façon |
| Arturia KeyStep 32 | marche, même façon |

Avec un vieux hub non alimenté (clé + clavier), ça n'a marché qu'une fois et
la clé n'était pas toujours vue : manque de courant ou hub trop ancien.
Le nom du clavier (message `NOM`) a été essayé sur le vrai Oric le
2026-12-08 avec l'Akai LPK25 Wireless : `AKAI LPK25 WIRELESS` s'affiche.
Le message définitif `NAME` a été essayé sur le vrai Oric le 2026-12-09 : le
nom s'affiche (modifié le 2026-12-09 by GliouCNR©70).

Méthode sûre : charger `clavier-midi.tap`, retirer la clé, brancher le
clavier. Pour la disquette `.dsk`, il faut un hub alimenté qui marche avec
la LOCI (allumé avant l'Oric).

## Recompiler

Récupérer d'abord les sous-modules, aux versions enregistrées. Le
sous-module `src/pico-extras` pointe vers un dépôt qui n'existe plus : on
prend le même commit chez Raspberry Pi (modifié le 2026-12-07 by
GliouCNR©70).

```
git checkout midi
git config submodule.src/pico-extras.url https://github.com/raspberrypi/pico-extras.git
git submodule update --init --checkout
(cd src/pico-sdk && git submodule update --init --checkout lib/tinyusb)
```

```
./compiler-mac.sh          # ou : ./compiler-mac.sh propre
./compiler-mac.sh sansdiag # sans la ROM de diagnostic
```

Le script explique ce qu'il faut : compilateur ARM 14.2.rel1 dans `~/opt`,
libc « nano » (`-DLOCI_NANO_LIBC=ON`, la libc complète ne tient pas en
RAM), et la ROM `locirom` dans `src/roms/` (non suivie par git). Par
défaut, il embarque aussi la ROM de diagnostic de Mike Brown, qui doit
alors être dans `src/roms/test108k.rom` (extraite du `.uf2` d'origine ;
projet d'origine : https://oric.signal11.org.uk/html/diagrom.htm). `sansdiag` compile
sans elle (`-DLOCI_DIAG_ROM=OFF`).
Le résultat est `build/src/loci-firmware.uf2`.
