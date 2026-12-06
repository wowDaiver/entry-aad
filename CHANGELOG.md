# Journal des versions

## Local 0.11.0-rc.1+usb.3 — 2026-11-10

- Automatic selection at Start: `auto PORT VID PID` chooses USB if the selected phone is present, otherwise the
  original wireless path. The choice is fixed until Stop/Start; cable changes do not switch a running service.
- USB: cached device descriptor and early claim of our own fresh AOA device close the observed race with BMW's
  vmostAuxInUSB. No detach, reset, takeover or BMW service stop is added. An already-owned accessory can still
  require unplug/replug before Start.
- PC: real supervisor process tests cover startup modes, fixed choice after cable changes, Stop, recovery, lock
  inheritance and invalid probes; original AA fixtures still pass. Native 146 startup/fake-USB tests also pass.
- Car: installed two custom AA binaries plus the auto setting with original backups and verified root RO. Actual
  absent-USB startup selected wireless; after the claim fix, ordinary iDrive startup with USB produced TLS, decoded
  video and user-confirmed image/controls, with no AA TCP connection. The working session was left running.


## Local candidate 0.11.0-rc.1+usb.1 — 2026-11-10

- PC: explicit USB/AOA byte transport, preserving the existing TLS session and all channel handlers. The selected
  phone alone receives vendor control requests 51/52/53; a fresh accessory must appear on the same physical port.
- PC: packet buffering, bounded partial I/O, cancellation, reconnect budget and interface release; no kernel driver
  detachment, device reset, set-configuration, BMW service restart, or phone hotspot change.
- PC: optional root-owned `usb-phone` selection file lets the existing iDrive supervisor launch USB instead of WPP/TCP.
  Music/navigation audio remain on BMW Bluetooth, as in the installed release. HMI plugin and video decoder unchanged.
- Car, X3 / 002_146: protocol 2 AOA from 04e8:6860 to 18d1:2d01 on port 3-1. Real USB TLS/discovery passed;
  the bounded display test decoded 2,123 frames with 0 dropped. User confirmed image, iDrive, Bluetooth audio,
  microphone and hotspot still enabled. Clean release/exit, no AA TCP connection observed.
- Car limitation: a released accessory can be claimed by BMW vmostAuxInUSB. Restart then requires unplug/replug;
  no takeover or BMW service stop was attempted. Active-stream unplug recovery, sustained stability and installation
  remain unvalidated. This is a separate experimental candidate, not an installed release.


Tous les changements notables de ce projet. Format inspiré de [Keep a Changelog](https://keepachangelog.com/fr/1.1.0/),
versions selon [SemVer](https://semver.org/lang/fr/).

Chaque version dit si elle a été **essayée en voiture** ou seulement **testée sur PC** (tests PC, et programmes ARM sous
QEMU avec les bibliothèques de la voiture).

## [Non publié]

## [0.11.0-rc.1] - 2026-11-10 · PC

Version candidate, **testée sur PC seulement** : à essayer en voiture avant la 0.11.0. Installée par-dessus la 0.10.0,
elle demande un redémarrage de l'unité.

### Corrigé

- Page vide de l'iDrive : ses délais (1, 3, 10 et 15 s) ne dépendent plus de l'heure de la voiture, que le GPS peut
  remettre à l'heure en roulant ([#2](https://github.com/Jiraiya43/entry-aad/issues/2)). Testé sur PC.
- Marche arrière : la page vide n'est plus redemandée par-dessus la caméra de recul quand celle-ci prend la main avant
  qu'Android Auto s'écarte ([#3](https://github.com/Jiraiya43/entry-aad/issues/3)). Testé sur PC.

### Modifié

- Sans fichier `vehicle`, le téléphone voit une BMW « iDrive » au lieu d'une « M340i », le modèle de la voiture d'essai
  ([#8](https://github.com/Jiraiya43/entry-aad/issues/8)). Le fichier `vehicle` donne le vrai modèle. Testé sur PC.
- Le superviseur `evo-trial` s'appelle maintenant `aa-supervisor` ([#7](https://github.com/Jiraiya43/entry-aad/issues/7)) :
  son programme est `/opt/aa/aa-supervisor`, et l'option `--trial-seconds` du service devient `--limit-seconds`.
  L'étape 3 de l'installation retire l'ancien programme. Testé sur PC.
- Le service annonce au téléphone la version du projet (fichier `VERSION`) comme version logicielle de l'unité, au lieu
  de la valeur fixe `1.3.33` ([#9](https://github.com/Jiraiya43/entry-aad/issues/9)). Testé sur PC.
- Origine des données venues d'ailleurs (certificat Android Auto, description du DHU de Google, images d'attente,
  relevés de la voiture) notée dans les fichiers et dans la licence. Les programmes sont inchangés.

## [0.10.0] - 2026-11-10 · voiture

Première version publique. Essayée sur une BMW G20 de 2019, logiciel iDrive `202111011321`.

### Ajouté

- **Android Auto sans fil** dans l'iDrive : le téléphone s'appaire en Bluetooth, puis rejoint le Wi-Fi de la voiture.
- **Appli iDrive** : ligne *Android Auto* du menu Media, avec Démarrer, Arrêter, démarrage automatique et aide. Android
  Auto lancé automatiquement reste à l'écran, molette sans effet sur l'iDrive.
- **Commandes d'origine** : molette, touches (NAV et MEDIA ouvrent les applis d'Android Auto), tactile, boutons du
  volant, bouton vocal vers l'Assistant, micro de la voiture.
- **GPS de la voiture** transmis au téléphone, jour et nuit, modes de conduite, caméra de recul, pastille du volume.
- **Guidage sur le compteur et la tête haute** : flèche, distance, rue, sortie de rond-point.
- **Contrôle de compatibilité** sans rien modifier (`evo-trial --compat`) et **procédure d'installation** par SSH
  ([docs/INSTALLATION.md](docs/INSTALLATION.md)), avec archive `entry-aad-X.Y.Z-armhf.tar` et empreintes.
- **Garde-fous** : l'appli se met en retrait si l'iDrive plante plusieurs fois après l'avoir chargée ; le Bluetooth est
  rendu à l'iDrive à l'arrêt.
- **Tests** : chaque octet envoyé au téléphone et au compteur est comparé à un relevé figé, sur PC et sous QEMU.

### Limites

- Essayée sur une seule voiture. La procédure d'installation a été répétée avec la BusyBox de la voiture sous QEMU, pas
  encore suivie sur une voiture.
- Voir les [limites connues](ROADMAP.md#limites-connues).

[Non publié]: https://github.com/Jiraiya43/entry-aad/compare/v0.11.0-rc.1...HEAD
[0.11.0-rc.1]: https://github.com/Jiraiya43/entry-aad/releases/tag/v0.11.0-rc.1
[0.10.0]: https://github.com/Jiraiya43/entry-aad/releases/tag/v0.10.0
