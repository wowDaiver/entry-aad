# Compatibilité

## Voitures concernées

Une BMW avec une **unité EntryNav2** (appelée EntryEVO dans son système) et le **Wi-Fi de CarPlay**. L'écran essayé
en voiture est le **1280x480** ; les autres tailles sont à l'essai (voir [plus bas](#autres-tailles-décran)).

Les NBT Evo, ID7 et MGU tournent sur d'autres systèmes : ce programme ne peut pas s'y exécuter. L'installation demande
aussi une connexion SSH à l'unité, avec son mot de passe root.

## Voitures essayées

La **voiture de référence** est celle sur laquelle le projet est développé et essayé.

| Voiture | Logiciel (`/etc/version`) | Contrôle de compatibilité | Dernière version essayée | Fonctions essayées |
|---|---|---|---|---|
| G20 de 2019 (référence) | `202111011321` | pas encore essayé en voiture | 0.12.0-rc.1 | celles du [README](../README.fr.md#ce-que-ça-fait), limites dans la [feuille de route](../ROADMAP.md#limites-connues) |

Chaque nouvelle voiture s'ajoute ici, avec son rapport de compatibilité ([ticket « Compatibility report »](https://github.com/Jiraiya43/entry-aad/issues/new/choose)).

## Ce que le contrôle vérifie

Le contrôle est l'étape 2 de l'[installation](INSTALLATION.md#2-contrôler-la-voiture). Il ne modifie rien : les
programmes restent dans `/tmp`, en mémoire.

| Commande | Point | Si le point échoue |
|---|---|---|
| `md5sum -c MD5SUMS` | Archive arrivée intacte | Recopier l'archive |
| `df -k /` | 16 Mo libres sur le système | Bloquant |
| Chargeur de l'unité, en mode liste | **Toutes les bibliothèques et fonctions appelées existent sur cette voiture** | Bloquant |
| `aa-supervisor --compat` : `abi` | Interface de l'iDrive pour ses applis, de la même taille | Bloquant |
| `vmost` | Fonctions de la molette et des touches, chargées à l'exécution | Bloquant |
| `mic` | Fonctions du micro | Douteux |
| `video`, `order` | **Démarrage à blanc :** taille de l'écran, emplacement de l'image, superposition des couches | Bloquant |
| `screen` | Écran d'une autre taille que 1280x480 : accepté, mais jamais essayé en voiture | Douteux |
| `alps`, `uuid`, `spp` | **Démarrage à blanc :** bibliothèque Bluetooth de même structure, profil reconnu, état lisible | Bloquant ; Bluetooth occupé : douteux |
| `running` | Android Auto tourne déjà : l'écran et le Bluetooth ne sont pas contrôlés | Information |
| `hotspot`, `gps` | Wi-Fi de la voiture disponible, GPS de la voiture reconnu | Information |

Deux mécanismes font ce travail :

- **Le chargeur du système de la voiture, en mode liste,** résout toutes les fonctions sans rien exécuter. Il ne donne aucune
  fausse alerte sur le système de la voiture de référence, et il détecte une fonction ou une bibliothèque retirée exprès.
- **`aa-supervisor --compat`** fait les mêmes lectures que le vrai démarrage, sans rien enregistrer. Il ne change rien au
  Bluetooth, n'allume pas le Wi-Fi et n'affiche rien. Le Bluetooth est lu dans la mémoire du processus BMW, sans
  l'interrompre.

## Lire le résultat

| Résultat | Sens | Installation |
|---|---|---|
| Aucune ligne `@block`, logiciel `202111011321` | Même logiciel que la voiture de référence | Possible |
| Aucune ligne `@block`, autre logiciel ou lignes `@warn` | Même type d'unité, mais rien ne prouve que tout se comporte à l'identique | Possible, et réversible |
| Au moins une ligne `@block`, ou une fonction absente | Il manque quelque chose sur cette voiture | À ne pas faire |

« Possible, et réversible » sera le cas le plus fréquent sur une autre voiture : toutes les fonctions appelées existent et
le démarrage à blanc passe, mais le contrôle ne peut pas prouver qu'Android Auto marchera jusqu'au bout.

## Autres tailles d'écran

Le service lit la taille de l'écran sur la voiture et règle l'image d'Android Auto dessus, sans réglage à faire.
Android Auto ne sait dessiner que trois tailles : le service demande la plus petite qui contient l'écran, dit au
téléphone de garder son affichage dans la zone visible, et ne montre que cette zone.

| Écran | Image demandée au téléphone | Zone montrée | État |
|---|---|---|---|
| 1280x480 | 1280x720 | les 480 lignes du haut | essayé en voiture (référence) : rien ne change |
| 800x480 | 800x480 | tout | testé sur PC, à l'essai sur un i3 ([#19](https://github.com/Jiraiya43/entry-aad/issues/19)) |
| jusqu'à 1920x1080 | 1920x1080 | la zone de l'écran, en haut à gauche | testé sur PC, jamais essayé |

La ligne `@ok|video|` du contrôle donne la taille lue. Un écran plus grand que 1920x1080 est refusé. Sur une autre
taille que 1280x480, le menu de l'appli iDrive et la pastille du volume n'ont jamais été vus : le rapport d'un
essai est le bienvenu.

## Une autre version de la bibliothèque Bluetooth

Android Auto emprunte un emplacement de la pile Bluetooth BMW, puis le rend. Pour vérifier cet emplacement, il lit ses tables
en mémoire. Sur une autre voiture :

1. Les tables sont trouvées dans la bibliothèque de cette voiture, par leurs noms exportés.
2. Leurs trois tailles doivent être celles de la voiture de référence. Sinon, la voiture est refusée, et le rapport donne
   ces tailles.
3. Chaque lecture recoupe deux copies de chaque identifiant. Au moindre désaccord, rien n'est modifié.
4. Après l'emprunt, Android Auto relit la table pour y retrouver son propre identifiant. Sinon, il s'arrête et rend
   l'emplacement.

Cette acceptation par la structure n'a été essayée que sur une copie modifiée de la bibliothèque de référence. Dans le pire
cas, un redémarrage de l'iDrive rétablit le Bluetooth.

## Ce qui protège quand le contrôle ne peut pas savoir

| Si ça diffère | Ce qui se passe |
|---|---|
| Écran ou couche vidéo inattendus | La vidéo vérifie sa cible et refuse de démarrer |
| Format du GPS de la voiture | Retour au GPS du téléphone |
| Compteur injoignable | Pas de flèches, le reste marche |
| L'appli fait planter l'iDrive | L'appli se désactive au troisième essai |
| Wi-Fi indisponible | Le service s'arrête avec un message |

Ces protections sont testées sur PC, jamais sur une autre voiture que celle de référence.

## Rappel NAV

Essai du 12 novembre 2026 sur G01 EntryNav2 `002.146.002` avec contrôleur avant CCS35up :
NAV ramène Android Auto connecté depuis le menu BMW, y compris après MENU et après une reconnexion.
Après Stop Android Auto, NAV conserve son action BMW et ne lance pas Android Auto. L'utilisateur et les journaux
confirment ces cas sur la base 0.12.0-rc.2 ; le portage sur la branche actuelle est testé sur PC.

Le fichier `/var/local/data/AA/nav-shortcut` active cette fonction, désactivée par défaut.
Seuls E5.03/C47 et C4F sont écoutés, dans un processus isolé ; l'état vMOST de HmiMain3D n'est
pas touché. Un état initial déjà appuyé, le toucher, un maintien ou un statut dupliqué ne
produisent pas de nouveau rappel. Sans `carlife-shortcut`, le lecteur n'envoie que des Get en lecture seule.

Appels, marche arrière, arrêt Android Auto et session déjà visible bloquent le rappel dans les tests PC.
Ces protections, les autres contrôleurs et la longue durée n'ont pas encore été essayés en voiture.
Le bouton d'accueil ci-dessous est un réglage distinct ; aucun délai USB n'est modifié.

## Slot natif CarLife sur l'accueil

Essai confirmé le 12 novembre 2026 sur G01 / EntryNav2 002.146.002, base rc.2 avec le service de la voiture :
le bouton natif est apparu avant les tuiles, l'appui rappelle Android Auto, Stop le masque et une nouvelle connexion
le réaffiche. NAV reste fonctionnel. L'iDrive a souscrit à CF1 avec son adresse réelle 0x0100 ; les journaux
confirment Status visible/caché et les appuis CE8 depuis l'accueil et la source Média.
Le fournisseur MOST utilise un client vMOST isolé, jamais de vmostConnect dans le processus BMW.
Le portage dans ce PR conserve le contrôle natif de la branche actuelle (pas de retour à l'ancien port UDP).
Les protections d'appel/marche arrière et la longue durée restent non validées en voiture.

La photo du résultat peut montrer le libellé et l'icône Android Auto : cette personnalisation a été appliquée
localement, séparément. Le PR conserve les ressources BMW d'origine. La duplication du point d'entrée du plugin
et de la source native est connue ; voir la proposition ConnectedDrive ci-dessous.

Mécanisme trouvé par RRudkinp dans [issue #55](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/55) ;
protocole également documenté par [deathwalker80](https://github.com/deathwalker80/nbt-aa-tile).

**Deux entrées dans Média/Radio.** La source native s'ajoute au point d'entrée permanent du plugin.
Après personnalisation, les deux peuvent s'appeler Android Auto. Proposition, comme dans
[issue #55](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/55) : laisser la source native
comme accès direct et déplacer le plugin dans ConnectedDrive, avec un libellé de gestion Android Auto.
Ce dernier doit toujours ouvrir Start/Stop/réglages, même connecté, au lieu de suivre `entry-direct`.
Le déplacement est une proposition pour revue, pas un changement appliqué ici. Les valeurs 4475/50 données
pour NBT Evo dans issue #55 doivent être vérifiées sur EntryNav2 avant modification de notre XML.
L'affichage du nom de téléphone via DeviceInfo reste une amélioration distincte.

Activation et désactivation des deux raccourcis : [maintenance](MAINTENANCE.md#rappeler-android-auto-avec-nav).
