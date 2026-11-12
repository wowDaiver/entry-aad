# Journal des versions

Tous les changements notables de ce projet. Format inspiré de [Keep a Changelog](https://keepachangelog.com/fr/1.1.0/),
versions selon [SemVer](https://semver.org/lang/fr/).

Chaque version dit si elle a été **essayée en voiture** ou seulement **testée sur PC** (tests PC, et programmes ARM sous
QEMU avec les bibliothèques de la voiture).

## [Non publié] · PC et essai NAV sur HU 146

- Profil v4 du raccourci : SHA vMOST exact du HU vérifié en ligne (code et symboles identiques au SDK,
  chemins de compilation différents). Comparaison littérale awk des hashes : le grep -x du HU refuse une
  ligne pourtant identique ; premier essai d'installation arrêté avant toute substitution de fichier.
- Prototype PC du slot natif CarLife, d'après [issue #55](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/55).
  Opt-in `carlife-shortcut`, désactivé par défaut ; écritures MOST supplémentaires : enregistrement du provider
  24.71, Status CF1 (0 visible / 1 caché), erreurs standard des abonnements inconnus, puis masquage et
  désenregistrement à l'arrêt. Aucun fichier BMW, libellé ou icône modifié. Le worker NAV isolé relaie HOME au HMI,
  qui partage Open AA et ses gardes (session connectée, Stop, appel, marche arrière). Refus si le slot est occupé.
  Kit v3 en dossier, contrôle ABI vMOST avant activation, restauration du plugin ET du worker NAV v3 testés.
  Essai EntryNav2 146 confirmé : bouton natif au bon emplacement, appui, disparition à Stop, retour après
  reconnexion et NAV fonctionnels. Habillage local Android Auto ensuite appliqué (text.db BMW et quatre PNG) et confirmé visuellement ;
  option séparée du kit v4, copies existantes utilisées, aucun fichier BMW inclus dans git.
- Essai combiné du 12 novembre : l'utilisateur confirme AA conservé en arrière-plan BMW et flèches présentes.
  Le focus Media réel est 0x1daf. Le probe et la publication de 0x7ff1 passaient, mais aucun bouton au bon
  emplacement n'a été confirmé. Le modèle fourni vient d'une autre voiture ; l'utilisateur confirme le slot
  CarPlay sur son propre HU. Seul Android est disponible pendant cet essai.
- À sa demande, suppression du chemin de création d'une tuile séparée (home_owned*) et de ses tests.
  Le dispatcher natif reste pour une inspection CarPlay en lecture seule. Aucune activation de bouton n'est
  proposée dans le kit v2 ; NAV, single-maneuver et correctif USB sont conservés.

- Dossier combiné du 12 novembre : rassemble le correctif G01 single-maneuver de la branche kombi,
  NAV et le prototype d'accueil dans la même branche/source. Kit : mise à jour et sauvegarde du service
  AA par 13-service-install, retour au service flèches précédent par 14-service-restore, aucun fichier BMW remplacé.
- USB en arrière-plan natif : une pause complète entre frames ne ferme plus la session après 5 s sans trafic.
  EOF et frames partielles gardent leur détection, et le retour projeté réarme le délai. Le sans-fil garde son délai.
- Le provider natif résout le focus de Media par l'état cible 20 ; type, état, focus et disponibilité du slot
  restent contrôlés. v6 journalise les métadonnées du probe et permet de le répéter sans reboot.

- Essai v4 : chargement et NAV confirmés, publication d'accueil refusée avant modification du menu.
  v5 résout les fonctions via le handle de libhmicom, pour éviter les adresses PLT canoniques de HmiMain3D.
  Le proc unit vient du CHmiGenMessenger vérifié de l'adapter, et non du champ d'un autre sous-objet.
  Une mise à jour préserve désormais le NAV déjà activé.
  Les contrôles du Build ID, des adresses et des vtables restent obligatoires. Essai du bouton encore en cours.

- Prototype accueil v4 : entrée propre `0x7ff1` dans le provider state 1, opérations routées par
  `CHmiCoroutineExecuteEvent` vers le proc unit natif, hors du thread `bmw::Looper` du PluginApp.
  Profil HMI/libhmicom vérifié ; aucune bibliothèque BMW distribuée. NAV reste identique au v3 essayé.
  Tests PC ASan/UBSan et ARM QEMU : cycle des références, publication/retrait et exécution native de coroutine
  avec la bibliothèque locale autorisée. Affichage et interaction sur le HU encore à vérifier.
  Dossier hors ligne v4 : mise à jour depuis v3, statuts/logs et retour au v3 NAV par `12-restore-nav.sh`.

- Essai du 2026-11-12 sur HU 146 : NAV rappelle AA connecté, y compris après MENU et une nouvelle connexion ;
  après Arrêter AA, NAV reste BMW sans lancer AA. Confirmé par l’utilisateur et les journaux ; appel/marche arrière
  et longue durée non essayés. Le probe d’accueil ne trouve pas le focus `0x2535`, même sur l’accueil à tuiles :
  aucun raccourci d’accueil activé. Redémarrage SSH suivi d’un écran noir ; menu et SSH restaurés par redémarrage
  matériel, cause non établie. [Compte rendu](docs/HOME_SHORTCUT.md#essai-sur-le-hu-146--12-novembre-2026).
- Base du prototype synchronisée avec 0.12.0-rc.2 ; conserve le choix USB et son redémarrage différé.
- Raccourci d’accueil limité à une session connectée, hors appel, marche arrière et arrêt ; déconnexion = restauration.
- NAV depuis iDrive : lecteur isolé E5.03/C47/C4F, shadow et deux Get en lecture seule vers le contrôleur,
  puis le chemin Open Android Auto existant. Aucun `vmostConnect` ajouté dans le processus BMW HMI.
  Le service 0.12 reste inchangé ; pas de lancement AA si déconnecté et pas de suppression de l’événement BMW.
- Kit autonome : remplace le seul plugin EntryAad et ajoute son lecteur NAV dans le même dossier, sauvegarde
  vérifiée sur Mac/HU, liens d’inode avant remplacement, retour root read-only, logs, état et restauration.
  Écritures réseau locales annoncées : transfert RAM, données/flags propres au projet, deux fichiers de plugin ;
  pas de reboot automatique. [Procédure russe complète](offline/home-shortcut/README-RU.txt).
- Distribution hors ligne sous forme de dossier prêt sur le Mac, avec transfert récursif du sous-dossier `kit`
  et vérification SHA-256 de chaque fichier ; aucune archive de distribution créée ni extraite sur le HU.

- Prototype de raccourci d'accueil, désactivé par défaut et limité au HMI `002_146_002` identifié par Build ID.
  `home-shortcut-probe` inspecte l'entrée sans changer le menu ; `home-shortcut` réaffecte temporairement l'entrée
  CarPlay de l'accueil à Android Auto, avec restauration de son action et de son dernier libellé natifs.
  L'ouverture partage le chemin AA du menu et ses gardes d'appel, marche arrière et arrêt. Testé sur PC avec
  ASan/UBSan, profil ABI vérifié statiquement et plugin compilé ARM ; aucun chargement ni essai sur le HU.
  L'emplacement exact dans le layout reste à vérifier. [Procédure et limites](docs/HOME_SHORTCUT.md).

## [0.12.0-rc.2] - 2026-11-11 · PC

Version candidate, **testée sur PC seulement** : à essayer en voiture. Elle change l'appli de l'iDrive : installée
par-dessus la 0.12.0-rc.1, elle demande un redémarrage de l'unité.

### Ajouté

- Menu de l'iDrive : la case **Câble USB au lieu du sans-fil** choisit le mode, sans PC ni SSH. Elle pose ou retire
  le fichier `usb` ; si Android Auto tourne, il s'arrête puis redémarre dans le nouveau mode. Le mode n'est jamais
  déduit de ce qui est branché : un téléphone mis en charge par un passager ne change rien. Une ligne d'aide
  rappelle que le son reste en Bluetooth. [Détails](docs/USB.md). Testé sur PC.
- Journaux : la qualité du Wi-Fi avec le téléphone, une ligne `[WifiLink]` à la connexion puis toutes les 10 secondes
  (fréquence, signal, débits, trames réémises et perdues, temps d'aller-retour). Lecture seule, journaux activés
  seulement, rien en mode USB. [Lire ces lignes](docs/MAINTENANCE.md#qualité-du-wi-fi). Testé sur PC.

### Modifié

- Installation : le numéro de version ne s'écrit plus que deux fois (commande `scp` et ligne `V=`), au lieu d'être
  répété dans chaque commande ([#19](https://github.com/Jiraiya43/entry-aad/issues/19)).
- Feuille de route : le câble USB n'est plus « hors périmètre », ses essais restants y sont listés, et le premier
  rapport de compatibilité d'une autre voiture y est noté ([#17](https://github.com/Jiraiya43/entry-aad/issues/17)).

## [0.12.0-rc.1] - 2026-11-11 · voiture

Version candidate, **essayée en voiture** sur une BMW G20 : Android Auto démarre en sans-fil comme par câble USB.
Restent à confirmer par câble : la tenue sur un long trajet, le débranchement en cours de route, et d'autres
téléphones et voitures. Les changements de la 0.11.0-rc.1 sont inclus ; la 0.11.0 ne sortira pas à part.

### Ajouté

- Android Auto par câble USB, expérimental et facultatif : avec le fichier `/var/local/data/AA/usb`, le service
  attend un téléphone Android sur les prises USB de la voiture au lieu de préparer le Bluetooth et le Wi-Fi. Sans ce
  fichier, rien ne change : Android Auto reste sans fil. Le son reste sur le Bluetooth de la voiture.
  [Activation et limites](docs/USB.md). Idée, premiers essais en voiture et observations sur le service USB de BMW :
  [@wowDaiver](https://github.com/wowDaiver) ([#18](https://github.com/Jiraiya43/entry-aad/pull/18)). Essayé en voiture.
- Nouvelle écriture vers un appareil de la voiture : les requêtes du mode accessoire (AOA 51, 52, 53) et une
  réinitialisation USB, envoyées seulement à un téléphone Android branché, et seulement en mode USB. Aucune interface
  USB n'est prise à un pilote ou à un programme BMW.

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

[Non publié]: https://github.com/Jiraiya43/entry-aad/compare/v0.12.0-rc.2...HEAD
[0.12.0-rc.2]: https://github.com/Jiraiya43/entry-aad/releases/tag/v0.12.0-rc.2
[0.12.0-rc.1]: https://github.com/Jiraiya43/entry-aad/releases/tag/v0.12.0-rc.1
[0.11.0-rc.1]: https://github.com/Jiraiya43/entry-aad/releases/tag/v0.11.0-rc.1
[0.10.0]: https://github.com/Jiraiya43/entry-aad/releases/tag/v0.10.0
