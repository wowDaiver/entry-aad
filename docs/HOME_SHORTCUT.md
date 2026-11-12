# Accès direct à Android Auto depuis l'accueil

Étude du 10 novembre et prototype du 11 novembre 2026, branche `feat/idrive-home-shortcut`.
**NAV, flèches et maintien USB en arrière-plan confirmés le 12 novembre 2026.
Le chemin de tuile séparée a été supprimé. Le provider CarLife fonctionne sur le HU 146 : bouton, appui, Stop/reconnexion et NAV confirmés par l’utilisateur.**

Le kit autonome pour la base officielle **0.12.0-rc.2** est décrit pas à pas dans
[README russe hors ligne](../offline/home-shortcut/README-RU.txt). Il inclut sauvegarde Mac/HU,
contrôles SHA-256, journaux, reprise de lecture après perte SSH et restauration. Les commandes
`touch` seules ne remplacent ni l’installation du nouveau plugin ni le redémarrage complet du HU.

## Nouveau chemin natif CarLife — essai confirmé le 12 novembre

[Issue #55](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/55) décrit le mécanisme trouvé par
RRudkinp : déclarer le device MOST 0x2471 (FB 0x24, instance 0x71) afin que HMI expose son propre slot CarLife.
L'implémentation autonome et le [protocole documenté](https://github.com/deathwalker80/nbt-aa-tile/blob/e2821cc440920034ce9a2b170d98ca4880621e37/docs/protocol.md)
de deathwalker80 ont servi de référence ; aucun binaire ou script QNX téléchargé n'est exécuté.
Notre code Linux utilise `libvmostclient`, indépendamment du transport DSI QNX. Un iPhone n'est pas requis.

- `carlife-shortcut` active le provider dans le worker NAV isolé. Désactivé par défaut, séparément du flag NAV.
- Avant enregistrement : contrôle de l'API, interrogation du slot, refus s'il est occupé ou si l'interrogation échoue.
- HMI fournit son adresse dans l'abonnement Set 0x001 (`01 addrBE functionBE`). Aucune adresse HMI devinée.
- Réponse CF1 Status : 0 visible, 1 caché. Seule une session connectée avec PID vivant et sans STOP est visible.
  Aucun autre état CarLife n'est publié. Les abonnements inconnus reçoivent l'erreur standard 20 10 functionBE.
- Set CE8, 1 octet : HOME sur le socket privé vers notre plugin. Le thread HMI appelle Open AA avec les mêmes
  gardes que le menu (session connectée, arrêt, appel, marche arrière), sans lancement d'une nouvelle session.
- Retrait du flag ou SIGTERM : masquage puis désenregistrement de notre seul provider ; NAV reste indépendant.
- Aucun changement du text.db, des images, du codage ni des services BMW. Le premier essai garde le nom et l'icône
  CarLife / « n. t. a. (ASIA) ». Le bouton est apparu au bon emplacement et l’appui ouvre AA ; aucun changement du codage n’a été nécessaire.

Le callback 146 `CHmiCarLifeManagerClient::onCarLifeAppStateChanged` à 0x025f5c60 confirme statiquement l'inversion
0/1 vers la disponibilité. L'API locale de `libvmostclient.so.1.6.0` a été inspectée ; son SHA-256 attendu est
82e7c8b8649eacd39fad85b9f7c5f1c8713ce61c3a8d3021614208ba52e75e3f.
Le kit refuse l'activation si la bibliothèque du HU diffère. Copie locale autorisée et vérification en ligne :
.text et .dynsym identiques au SDK, .rodata ne change que par les chaînes du chemin de compilation.
Le profil v4 accepte le SHA exact du HU. BusyBox grep -x a refusé une ligne pourtant identique ; les listes de
hashes utilisent donc une comparaison littérale awk, sans assouplir les profils autorisés. L’essai EntryNav2 a ensuite confirmé le fonctionnement, indépendamment des résultats NBT Evo.

Tests courts : protocole et état avec ASan/UBSan sur PC ; worker ARM sous QEMU avec faux serveur MOST,
appui HOME distinct de NAV, déconnexion, refus d'un slot occupé et nettoyage sur SIGTERM. Pas de test longue durée.


### Résultat en ligne du profil v4

HU 146, nouveau boot et mapping du plugin vérifiés après un unique reboot SSH.
L’utilisateur confirme le bouton natif présent, trois appuis visibles dans les logs HMI, puis disparition à Stop,
retour après reconnexion et NAV fonctionnel. Le contrôleur réel appris par MOST est 0x0100 ; CF1 Status=0/1
et CE8 ont été observés. Le worker reçoit aussi les appuis depuis la source Media. Root read-only à la fin.
Le service reste exactement 2ee9ff034217dc1750e6faa6329653dbd9cb0e5e60fdd8a00aed15fc7c6161bb.
Plugin : a84229a967b850b6bce4f38b9d813640c5c9f93316923801aad2b4599772257e.
Worker : 79385a845e9356a41dfc45d8cf90d8e1e1d344d87ba8b504e00fc5d95c0cee1a.
Personnalisation locale appliquée ensuite à la demande de l’utilisateur : 504 lignes CarLife dans 28 langues
de bmw/db/text.db et quatre PNG, mêmes dimensions. Libellé Android Auto et icônes visuellement confirmés
après nouveau boot. Aucun nouveau backup : les copies existantes ont servi de référence ; hard links
sur root pour retenir les inodes mappés. Programme et fichiers BMW dérivés restent hors git, dans le dossier
local artifacts/entry-aad-carlife-look-20261112-v1 (scripts check/apply/restore). Le kit fonctionnel v4 reste séparé.

## Essai sur le HU 146 — 12 novembre 2026

La base officielle 0.12.0-rc.2 et les trois fichiers HMI/App/Core ont été vérifiés par SHA-256 avant installation.
Le plugin `entryaad-app-10+shortcuts-v3` est chargé ; le `onInit` natif retourne 1. Le root ext4 est revenu en lecture seule.

NAV est confirmée en voiture par l’utilisateur et par les journaux : retour vers la session AA existante depuis iDrive,
plusieurs MENU → NAV, navigation BMW seule après Arrêter AA sans relancer AA, puis retour AA après une nouvelle connexion.
Le lecteur vMOST reste le même pendant l’arrêt et la relance de la session AA. Il reste activé sur ce HU.
Les gardes appel/marche arrière, le démarrage suivant du véhicule et une longue durée ne sont pas validés par cet essai.

Deux probes, dont un avec l’accueil à tuiles affiché, retournent `focus 0x2535 not built yet`.
Le lookup natif ne trouve donc pas l’entrée attendue : absence réelle et limite de ce lookup restent à distinguer.
Ni réaffectation, ni clic sur un raccourci AA d’accueil ne sont validés. `home-shortcut` et `home-shortcut-probe` ont été retirés.
Il faut un autre chemin d’enregistrement ou une recherche native corrigée ; ne pas forcer la disponibilité ou le codage.

Après la commande SSH `reboot`, l’écran est resté noir et SSH a été indisponible (reset avant authentification, puis timeout).
Un redémarrage matériel par l’utilisateur a rendu le menu et SSH ; le nouveau plugin a ensuite été chargé avec succès.
La cause de cet incident de redémarrage n’est pas établie. La procédure conseille désormais le redémarrage matériel habituel.
Les journaux privés et les sauvegardes restent dans `artifacts/entry-aad-shortcuts-0.12-offline-v3/reports`, hors git.

## Comportement recherché

Une ligne « Android Auto » au bas de la tuile Media/Radio de l'accueil, accessible
à la molette et au tactile, qui ramène directement à la projection. Le menu
Media → Android Auto reste accessible pour arrêter le service et modifier ses réglages.
Une nouvelle tuile indépendante serait un autre résultat : elle ne reproduit pas
la ligne sous Media montrée dans la référence.

| État au clic | Comportement attendu |
|---|---|
| Téléphone connecté, projection en arrière-plan | Montrer la session existante et reprendre la gestion du focus |
| Connexion en cours | Restaurer l’entrée native, sans lancer de service |
| Service arrêté | Restaurer l’entrée native, sans lancer de service |
| Arrêt en cours | Attendre la fin de l'arrêt |
| Appel ou marche arrière | Laisser la priorité à l'interface native |

La ligne doit rester utilisable après MENU et après une reconnexion. Son libellé
et son action doivent toujours désigner la même fonction. L'accès à CarPlay doit
être conservé ; une éventuelle réutilisation de son emplacement exige une règle
explicite de sélection et de restauration.

## Ce qui existe dans l'application

`hmiapp/EntryAad.xml` enregistre une entrée dans l'état natif 20
(`ST_Ent_Selection`), avec le focus 32752. Cela donne un point d'entrée dans Media,
pas un enregistrement dans une tuile de l'accueil.

`hmiapp/entry_aa_app.cpp::onEntry` possède déjà un chemin direct lorsque le fichier
`/var/local/data/AA/entry-direct` est présent et que `readyToShow` accepte l'état.
Sinon, il ouvre le menu de l'application et démarre le service s'il est arrêté.
`onStartRow` réutilise aussi la gestion de projection de `HoldMachine`.

Le futur accès d'accueil doit partager cette logique de session et de focus,
avec un clic direct indépendant du réglage historique `entry-direct`. Il ne doit
pas posséder un second lanceur, un autre canal de contrôle ou sa propre couche vidéo.
Le prototype partage `HoldMachine::showAndHold` et la décision testable `projectionEntryAction`.
`openConnectedProjection` rappelle seulement une session connectée depuis le raccourci et NAV ;
il ne peut pas lancer le service si le téléphone se déconnecte entre le clic et son traitement.
La ligne Démarrer/Ouvrir conserve son comportement 0.12. Un appel, une marche arrière
ou un arrêt en cours bloque le rappel connecté.

## Résultats sur la copie du logiciel 002_146_002

Module étudié : `HmiMain3D`, ELF32 ARM little-endian.

```text
Build ID: b5549e3078e3a347b8f1bf856a36e13c456547db
SHA-256: 6250c2b96cd4634cb82fe9bcdce3a9b6f95b25b28b55149ef7f38090d353822d
```

Les adresses suivantes sont des **adresses virtuelles ELF**, pas des adresses
utilisables dans un processus. Les symboles Thumb portent un bit 0 supplémentaire
dans la table des symboles ; les adresses de code ci-dessous l'omettent.
Aucun binaire, désassemblage BMW ou relevé de mémoire ne fait partie de ce document.

| Point observé | ELF VA | Observation statique |
|---|---|---|
| `CMappings::init` | `0x03456304` | Construit la table des types de boutons RHMI |
| `TAG_MAINMENUENTRYBUTTON` | `0x04056cc0` | Pointe vers le texte `mainMenuEntryButton` |
| `CHmiDescription::load` | `0x02c5d808` | Lit les paramètres d'insertion et le point d'entrée RHMI |
| `CHmiActivityMainMenu::registerPlayer` | `0x02542814` | Enregistre les applications natives ; traite spécialement le type CarPlay |
| `CHmiActivityMainMenu::onCarPlayStateChanged` | `0x02540b6c` | Met à jour les modèles et la disponibilité de l'entrée CarPlay de l'accueil |
| `CHmiCarPlayMainMenuEntry::execute` | `0x025eafb6` | Action native de l'entrée CarPlay de l'accueil |
| `CHmiCarPlayPadController::padClicked` | `0x025e3bd4` | Autre chemin de clic, via le contrôleur natif de la tuile |
| `CEntInfoAdapterMainMenuEntertainmentHero::getMainMenuEntry` | `0x027dc3a8` | Cherche l'entrée Media par le focus `0x1c8a` |

### Le tag XML ne suffit pas

Le chemin à `0x03456e84` interroge le variant `0x4e71`. Si ce variant est vrai,
la séquence `0x03456eac..0x03456ec6` ajoute à `ENTRY_MAPPINGS` la paire :

```text
mainMenuEntryButton → CAbstractEntryButton
```

Une chaîne de diagnostic décrit ce chemin comme un mode de compatibilité RHMI.
Le tag est donc une autre description de bouton d'entrée dans ce chemin ; son
nom ne prouve pas l'ajout d'un raccourci sous Media. La valeur réelle du variant
et le résultat d'une intégration XML ne sont pas connus par cette seule analyse.
Remplacer `entryButton` par `mainMenuEntryButton` dans le XML de production n'est
pas une implémentation du raccourci.

### L'accueil possède un chemin CarPlay spécifique

Dans `onCarPlayStateChanged` :

- à `0x02540bc8`, le focus recherché dans le fournisseur de menu est `0x2535` ;
- à `0x02540c06` et `0x02540c14`, les modèles normal et aperçu reçoivent
  `CarplayCodedBool` ;
- à `0x02540c1e..0x02540c28`, l'état transmis au callback choisit la disponibilité
  2 ou 0 de l'entrée ;
- à `0x02540c32`, le chemin de désactivation référence aussi le focus Media `0x1c8a`.

Dans `registerPlayer`, le type d'application `0x10` prend le chemin spécialisé
qui construit un `CHmiCarPlayMainMenuEntry` à `0x0254290e`. L'enregistrement
vérifie auparavant les types déjà enregistrés : se déclarer simplement comme
une deuxième application CarPlay n'est pas une solution établie.

Ces observations donnent des points d'étude concrets. Elles ne prouvent ni
l'identité de la ligne visible sur la référence, ni la possibilité d'insérer
une deuxième ligne, ni le lifetime d'un objet dans le processus HMI réel.
Il faut distinguer `CHmiCarPlayMainMenuEntry` de `CHmiCarPlayMenuEntry`, utilisé
aussi dans d'autres menus.

## Prototype préparé hors voiture

Le premier prototype réaffecte temporairement **l'entrée native CarPlay de l'accueil** à Android Auto.
Le libellé devient « Android Auto » uniquement pendant une session connectée autorisée. L'emplacement exact de cette entrée
dans le layout réel reste à observer : l'analyse ne prouve pas encore qu'elle correspond à la ligne sous
Media de la référence. L'ajout d'une seconde ligne indépendante et un aperçu AA ne sont pas implémentés.

| Fichier dans `/var/local/data/AA` | Effet au prochain poll HMI (normalement chaque seconde) |
|---|---|
| Aucun des deux fichiers | Aucun accès aux objets natifs du raccourci |
| `home-shortcut-probe` seul | Diagnostic du type, du focus, des slots, du libellé et de la disponibilité ; aucun changement de menu |
| `home-shortcut` | Réaffectation expérimentale de l'entrée CarPlay de l'accueil si les vérifications passent |

Le mode actif a priorité si les deux fichiers existent. Les messages `[HomeShortcut]` utilisent le journal
existant de l'application ; activer aussi `maintenance` pour les conserver. Les scripts `04-enable` et `08-nav-enable` les activent séparément après vérification.

Retirer `home-shortcut` rend à l'entrée son action et son dernier libellé natifs au prochain poll.
La même restauration se fait à la finalisation/destruction de l'application. Les autres menus CarPlay
ne sont pas réaffectés. La fonction Arrêter AA reste dans Media → Android Auto ; arrêter le service AA
restaure le raccourci natif. Le fichier reste présent pour la prochaine connexion, sans redémarrer AA.

### Implémentation et refus

- `home_shortcut_native.cpp` vérifie le Build ID du **programme principal chargé**, puis les adresses de
  19 symboles nommés avec son load bias. Il ne convertit pas aveuglément une adresse ELF en fonction.
- Une référence intrusive native retient l'entrée. Le type exact est vérifié par l'adresse de sa vtable,
  le focus doit être `0x2535`, la disponibilité 2, le libellé une chaîne ou un ResourceHandle.
  Une entrée cachée ou différente reste inchangée ; le prototype ne force pas sa visibilité.
- `home_shortcut.cpp` copie les 66 mots de la table, en conserve les headers et le groupe secondaire,
  puis remplace seulement `execute` et les trois setters de libellé dans **sa copie privée**. La table
  BMW partagée reste intacte. Le vptr de cette seule instance est temporairement remplacé en mémoire.
- Les changements de libellé natifs sont conservés, y compris les ResourceHandle. Une écriture directe
  qui contourne les setters est détectée par comparaison avec le libellé affiché par le prototype.
- Un clic met seulement un booléen en attente et poste un Runnable sans délai dans la file de l'application.
  L'application consomme cette demande sans attendre son poll de statut (qui reste un secours),
  relit l'état du service et les gardes d'appel/marche arrière/arrêt, puis utilise le chemin AA existant.
  Plusieurs clics entre deux polls sont coalescés ; aucun nouvel appel réseau automobile n'est ajouté.
- Un clic reçu sur un autre thread est ignoré. Un setter natif appelé sur un autre thread, ou un changement
  de vtable, de disponibilité ou de libellé inattendu, empêche l'ouverture AA. Le poll restaure l'entrée et
  bloque la réactivation jusqu'au retrait du fichier `home-shortcut`.
- Le plugin est conservé en mémoire jusqu'à la fin du processus HMI avec `RTLD_NODELETE` lorsque le mode
  actif est demandé. Ainsi un callback déjà lu avant la restauration peut terminer sans accéder à une
  application ou une entrée libérée. Cela ne conserve pas le service AA en fonctionnement.

Les contrats de thread, les notifications des modèles, la forme visible de la tuile et la coexistence
réelle avec CarPlay restent à vérifier sur le HU. Le prototype n'a pas été chargé dans HmiMain3D.
Seul `execute` de l'entrée de menu est réaffecté : le chemin distinct
`CHmiCarPlayPadController::padClicked` reste natif. Il faut donc identifier séparément le clic sur la ligne
et le clic sur le corps de la tuile ; le second pourrait encore ouvrir CarPlay. Ni le tactile ni la molette
sur le layout réel ne sont déclarés validés par les tests du faux menu.

### Vérifications hors voiture

Le test `tests/test_home_shortcut.cpp` utilise un faux fournisseur natif et exécute le véritable code de
réaffectation/restauration : refus des objets inattendus, quatre slots, références, ResourceHandle/chaînes,
clics en attente, changements natifs directs, autre propriétaire, autre thread et notifications réentrantes.
Il vérifie aussi les décisions de lancement/attente/affichage et les gardes appel/marche arrière/arrêt.

```sh
c++ -std=c++11 -Wall -Wextra -Werror -g -O1 -fsanitize=address,undefined -pthread \
    tests/test_home_shortcut.cpp hmiapp/home_shortcut.cpp -o /tmp/test-home-shortcut
/tmp/test-home-shortcut
python3 tests/test_home_shortcut_abi.py /path/to/HmiMain3D --readelf /path/to/llvm-readelf
```

Le test ABI compare le profil, le Build ID, les adresses, les quatre slots et les headers à une copie
locale du firmware ; il n'exécute aucun code BMW. Le test de `HoldMachine` est également rejoué avec les
sanitizers. La compilation ARM utilise les headers/libstdc++ GCC 4.7 et les copies de bibliothèques 146
préparées uniquement pour le linker ; les bibliothèques BMW originales restent inchangées.
La compilation/link ne prouve pas le chargement du plugin ou l'exécution de ses callbacks sur le HU.

Sur ce Mac, `make check` s'arrête à l'outil `shellcheck` absent ; les dépendances hôte D-Bus sont également
absentes. Les contrôles de formatage, ruff, les tests ciblés et le test ABI sont exécutés séparément.

### Première vérification future sur le HU

1. Comparer le plugin actuellement installé à cette branche avant de préparer sa mise à jour et sa sauvegarde.
   Le binaire de travail n'est pas un paquet de déploiement validé.
2. Commencer avec `maintenance` et `home-shortcut-probe` seuls. Ouvrir l'accueil, relever la ligne
   `[HomeShortcut]` et confirmer quel composant correspond au focus natif. Un refus ne doit pas être contourné.
3. Si le probe correspond à l'interface attendue, tester le mode `home-shortcut` : libellé, molette, tactile,
   téléphone connecté, connexion en cours et service arrêté. Seule une session connectée doit être rappelée
   par `showAndHold` ; aucun lancement depuis le raccourci déconnecté.
4. Vérifier MENU → retour AA, arrêt/redémarrage AA, reconnexion, caméra et appel.
5. Retirer `home-shortcut`, vérifier le retour du libellé et de l'action CarPlay, puis la réactivation.
   Terminer par la désactivation des deux fichiers et la récupération des journaux.

Aucun accès au véhicule n’est effectué pour préparer ce prototype. Le kit contient sa procédure d’installation
et d’activation future, mais n’a pas été exécuté sur le véhicule pendant cette préparation.


### NAV depuis iDrive (base 0.12)

`nav-shortcut` active un lecteur isolé installé à côté du plugin. Le plugin le lance avec
`posix_spawn` et un socket datagramme privé hérité. Le lecteur se termine avec son parent ;
sa panne bloque les relances jusqu’au retrait/rétablissement du fichier, sans boucle de démarrage.
`libvmostclient` garde un état global : aucun `vmostConnect` supplémentaire n’est fait dans HmiMain3D.

Le lecteur reçoit les copies E5.03/C47/C4F, avec shadow et deux Get en lecture seule. Les
doublons, le toucher (4), les états inconnus et la première touche déjà maintenue sont ignorés.
Un front NAV demande le chemin Open Android Auto seulement si AA est connecté mais masqué,
hors appel, marche arrière et arrêt. Le service 0.12 conserve ses propres entrées quand AA est visible.
Il ne s’agit pas de supprimer l’événement BMW : un bref passage par la navigation native est possible.
`/tmp/entry-aad-nav.log` et les lignes `[NavShortcut]` sont récupérés avant reboot par le kit.

## Reproduire l'inspection hors voiture

Avec une copie locale autorisée de ce même `HmiMain3D` et LLVM :

```sh
llvm-readelf --notes /path/to/HmiMain3D
llvm-objdump -d --triple=thumbv7-linux-gnueabihf --demangle \
    --start-address=0x03456304 --stop-address=0x03457160 /path/to/HmiMain3D
llvm-objdump -d --triple=thumbv7-linux-gnueabihf --demangle \
    --start-address=0x02540b6c --stop-address=0x02540c8c /path/to/HmiMain3D
llvm-objdump -d --triple=thumbv7-linux-gnueabihf --demangle \
    --start-address=0x02542814 --stop-address=0x02542c18 /path/to/HmiMain3D
```

Vérifier d'abord le Build ID et le SHA-256 ci-dessus. Les plages ne sont pas un
profil d'exécution et ne doivent pas être appliquées à une autre version.
Les preuves détaillées et les binaires de travail restent hors de git. La branche contient le prototype,
ses tests et cette procédure ; aucune validation matérielle ou publication de version n'est revendiquée.


## Prototype v4 : entrée propre et dispatcher natif (12 novembre 2026)

Le probe v3 tournait sur le thread `bmw::Looper` du PluginApp. Son absence de résultat ne prouve
pas que CarPlay manque dans tous les contextes natifs. v4 ne réutilise pas cet objet : il ajoute
un `CHmiMainMenuEntry` propre, focus réservé `0x7ff1`, dans le provider principal state 1.
Le domaine et la priorité viennent de l'entrée Media vérifiée ; la cible native de repli est Media.
L'action et le libellé Android Auto utilisent la lease du prototype, avec un propriétaire et des
références explicites. Une collision empêche l'ajout ; un retrait échoué conserve les références
pour réessayer sans libérer un objet publié. Aucun autre point de menu n'est retiré.

Toutes les opérations de menu passent par `CHmiCoroutineExecuteEvent` et le proc unit du connecteur
natif. Build IDs, adresses des symboles et vtables sont vérifiés avant l'envoi. Le module propre
reste chargé pendant la vie des callbacks. La copie autorisée de `libhmicom.so` reste dans les
artifacts ignorés pour analyse locale ; elle ne fait partie d'aucun kit ni commit.

Validation avant essai : tests de cycle de vie ASan/UBSan, profil ABI HMI 146, compilation ARM,
exécution ARM sous QEMU du cycle d'entrée et du setter/executor natif de coroutine (RTTI,
shared_ptr, step(false), destruction), tests du kit sur hôte et BusyBox 1.21 sous QEMU.
Le test natif libère explicitement événement/job puis quitte sans tester la destruction globale
hors HMI des bibliothèques BMW. Le lecteur NAV du kit est identique octet par octet au v3 validé.
L'affichage, la position et la sélection du point propre restent à vérifier sur le véhicule.

Le dossier prêt est `artifacts/entry-aad-shortcuts-0.12-offline-v4` ; suivre
[la procédure russe](../offline/home-shortcut/README-RU.txt). Le script `12-restore-nav.sh`
restaure le plugin v3 validé avec NAV actif et accueil désactivé ; le script `06-restore.sh`
restaure la base officielle sauvegardée. Chaque changement de plugin nécessite un redémarrage
matériel complet du HU, jamais lancé automatiquement par le kit.


### Suite de l'essai : v4 chargé, correctif v5

Le redémarrage SSH du second essai est confirmé par un nouveau boot_id, mais seulement après
une longue attente : les resets SSH initiaux et l'absence de réaction immédiate de l'écran
n'indiquaient pas encore son résultat. Le v4 retourne onInit=1 et redémarre le lecteur NAV.
Son probe refuse le dispatcher avant toute publication. Les adresses PLT canoniques de
HmiMain3D imposent une résolution via le handle de la libhmicom déjà chargée.

La vérification limitée des pointeurs du propre plugin/connector et le constructeur 146
confirment CHmiGenMessenger à adapter+0x108 ; init conserve le proc unit sortant à +0x10.
CommAdapterBase est un sous-objet à +0x54, et son champ optionnel proc unit est nul ici.
v5 prend la même queue que les invoke natifs, vérifie les vtables messenger/AppProcUnit,
et conserve les contrôles Build ID/adresses. La copie de code BMW reste locale ignorée.
La publication et l'interaction restent à vérifier avec v5.


## Dossier combiné du 12 novembre 2026

La branche inclut maintenant les six fichiers du correctif single-maneuver, importés du checkout
`fix/kombi-single-maneuver` sans modifier ce checkout, ainsi que le prototype home et NAV.
Le service installé lors des essais v4/v5 conservait SHA 664168fb… et son log annonçait le graphe
single-maneuver ; aucune perte de ce correctif binaire n'est établie par la disparition des flèches.
Deux sorties vers BMW ont coupé la session USB par le délai « No data from phone for 5 s ».
Le dossier combiné ajoute une règle USB limitée aux pauses entre frames pendant le focus natif,
avec détection EOF maintenue et délai réarmé au retour AA. Validation voiture encore à effectuer.

Le probe v5 atteint le proc unit et le provider, puis refuse l'identité/layout Media avant toute
publication. v6 utilise le lookup natif par état cible et journalise les métadonnées exactes.
L'affichage d'un bouton n'est pas encore confirmé. La procédure russe donne le dossier combiné,
les deux sauvegardes et les retours séparés service/plugin.


## Correction de cible et nettoyage (12 novembre 2026)

L'utilisateur veut le slot natif CarPlay à gauche avant les tuiles, comme l'exemple,
et demande explicitement de supprimer la tentative de tuile indépendante. L'exemple
photo vient d'une autre voiture ; il confirme ensuite que CarPlay apparaît aussi dans
ce même emplacement sur son HU. Aucun iPhone n'est disponible pour cet essai.

Le binaire v6 a pu publier sa propre entrée 0x7ff1 et la retirer, mais l'utilisateur
n'a pas confirmé sa présence au bon endroit. Les deux flags home ont été retirés ;
NAV et kombi-single-maneuver restent actifs, AA reste connecté. L'inspection limitée
du provider state 1 après retrait relève six entrées natives, toutes de type de base,
sans objet CHmiCarPlayMainMenuEntry. Le receiver natif de son delegate est bien un
CHmiActivityMainMenu, dont les wrappers StartmenuPlus normal/preview sont nuls dans
ce contexte. Cette observation ne prouve pas l'absence du slot dans le contexte actif.

Le code home_owned.cpp/.hpp/home_owned_native.cpp et ses tests sont supprimés.
La coroutine vérifiée est conservée uniquement pour inspecter une entrée CarPlay
existante ; elle ne crée ni entrée ni objet UI et ne modifie pas le menu. Le kit v2
refuse 04-enable. Le service reste identique au v1 confirmé en voiture : NAV,
single-maneuver et maintien USB background sont préservés. L'implémentation du slot
reste à faire après identification du composant CarPlay actif ; aucune réussite de
la boutonnerie n'est revendiquée.
