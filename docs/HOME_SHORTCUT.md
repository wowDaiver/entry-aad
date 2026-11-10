# Accès direct à Android Auto depuis l'accueil

Étude du 10 novembre 2026, branche `feat/idrive-home-shortcut`.
**Analyse statique uniquement : aucun bouton ajouté, aucun essai en voiture.**

## Comportement recherché

Une ligne « Android Auto » au bas de la tuile Media/Radio de l'accueil, accessible
à la molette et au tactile, qui ramène directement à la projection. Le menu
Media → Android Auto reste accessible pour arrêter le service et modifier ses réglages.
Une nouvelle tuile indépendante serait un autre résultat : elle ne reproduit pas
la ligne sous Media montrée dans la référence.

| État au clic | Comportement attendu |
|---|---|
| Téléphone connecté, projection en arrière-plan | Montrer la session existante et reprendre la gestion du focus |
| Connexion en cours | Montrer l'état de connexion, sans lancer un deuxième service |
| Service arrêté | Démarrer la connexion et montrer son état |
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
Ce partage reste à implémenter.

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

## Chemin retenu pour le prototype

Étudier l'entrée native de l'accueil et ses modèles avant de modifier le XML ou
de détourner une action. L'adaptateur éventuel doit rester dans le plugin HMI et
appeler la logique de projection existante sur son thread autorisé.

1. Relever en lecture seule les objets natifs correspondant aux focus `0x1c8a`
   et `0x2535`, leur type dynamique, leur fournisseur, leur disponibilité et les
   modèles normal/aperçu. Comparer les états déconnecté, CarPlay disponible et AA
   connecté en arrière-plan. Aucun changement de codage nécessaire à ce relevé.
2. Confirmer quel composant dessine et reçoit le clic de la ligne au bas de Media.
   Vérifier si le fournisseur accepte une entrée supplémentaire à cet endroit.
   Une nouvelle entrée est préférable à une prise de contrôle de CarPlay.
3. Établir les interfaces exactes de notification, l'ownership, le thread et la
   destruction. Un nom de symbole ou un numéro de slot déduit ne suffit pas.
4. Ajouter un prototype désactivé par défaut, avec identification du logiciel,
   vérification de la structure attendue et refus sur une structure inconnue.
   Tout état modifié doit avoir une restauration définie, y compris à l'arrêt.
5. Vérifier les scénarios du tableau, MENU → retour AA, reconnexion, caméra,
   appel, tactile, molette, CarPlay et désactivation du prototype.

Le 10 novembre, la tentative de connexion TCP à SSH du HU a expiré ; aucune
session authentifiée ni modification du HU n'a été effectuée pour cette étude.
Le relevé de l'étape 1 reste nécessaire avant une intégration native. Les
observations statiques seules ne justifient pas un patch de vtable, d'adresse
fixe, de fichier BMW ou de codage.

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
Les preuves détaillées restent hors du dépôt ; cette branche ne contient que
l'analyse et le plan d'intégration, pas une fonctionnalité installable.
