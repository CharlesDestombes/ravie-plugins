# Prism Live : guide de prise en main et de test

Ce guide accompagne le premier essai de **RAVIE Prism Live** avec le vrai matériel : table de mixage, contrôleur MIDI, boîtier Enttec DMX USB Pro, PAR, lyres, laser et vidéoprojecteur. Suis-le dans l'ordre. La checklist de la fin récapitule tout ce qu'il faut vérifier.

> Repères : les noms en MAJUSCULES sont les boutons de l'appli. Laisse la souris sur un bouton : une infobulle rappelle à quoi il sert.

---

## 1. Installer

1. **Récupérer l'installeur** :
   - dernière version : onglet **Actions** du dépôt GitHub, dernier build vert, section *Artifacts*, archive `RAVIE-plugins-Windows` ;
   - ou version publiée : onglet **Releases**.
2. **Lancer** `RAVIE-plugins-Setup.exe` et laisser cochée la case **Prism Live**.
   - Windows affiche « Windows a protégé votre ordinateur » (SmartScreen) : clique sur *Informations complémentaires* puis *Exécuter quand même*. C'est normal : l'installeur n'est pas signé (la signature coûte un abonnement, on s'en passe). Le message revient à chaque nouvelle version ; il ne veut pas dire que le fichier est dangereux.
   - Si le navigateur (Edge, Chrome) bloque le téléchargement : menu *...* du téléchargement > *Conserver* > *Conserver quand même*.
3. L'appli est installée dans `C:\Program Files\RAVIE\RAVIE Prism Live.exe`, avec un raccourci dans le menu Démarrer (et sur le bureau si tu l'as coché).
4. **Pare-feu** : l'installeur autorise lui-même Prism Live sur les réseaux **privés** (Ableton Link, télécommande du téléphone) ; les wifi publics restent fermés. Si tu lances le .exe sans passer par l'installeur, Windows pose la question au premier lancement : réponds **Autoriser** sur les réseaux privés.
5. **Version** : **RÉGLAGES... > À PROPOS** affiche la version (date et numéro, par exemple « VERSION DU 8 DÉCEMBRE 2026 (bb95b26) »). Donne-la quand tu signales un souci.

### Sur Mac

Prism Live existe aussi pour Mac (puce Apple M1 à M4 ou Intel, macOS 11 ou plus récent). Tout fonctionne comme sur Windows, sauf la sortie SPOUT (propre à Windows).

1. **Récupérer** `RAVIE-Prism-Live-Mac.dmg` : onglet **Actions**, build vert « Prism Live Mac », section *Artifacts* (ou onglet **Releases**).
2. **Installer** : double-clic sur le .dmg, glisser **RAVIE Prism Live** sur **Applications**.
3. **Première ouverture** : l'appli n'est pas notarisée par Apple (il faudrait un compte développeur à 99 $/an, on s'en passe), macOS la bloque une fois, puis à chaque nouvelle version. Ce n'est pas un virus : c'est le message de toute appli non notarisée.
   - macOS 15 Sequoia et plus récent : double-clic, *Terminé*, puis **Réglages Système > Confidentialité et sécurité**, rubrique *Sécurité* : **Ouvrir quand même**, et confirmer avec le mot de passe.
   - macOS 11 à 14 : **clic droit > Ouvrir** sur l'appli dans Applications, puis **Ouvrir**.
   - En dernier recours (« l'appli est endommagée ») : dans le Terminal, `xattr -dr com.apple.quarantine "/Applications/RAVIE Prism Live.app"`.
4. **Autorisations** : répondre **Autoriser** au **Microphone** (Prism écoute l'entrée audio) et au **Réseau local** (Ableton Link, télécommande). Refusé par erreur : Réglages Système > Confidentialité et sécurité > Microphone (ou Réseau local), puis relancer l'appli.
5. **Raccourcis** : plein écran de la fenêtre de contrôle avec **Cmd + Ctrl + F** (F11 sur Windows) ; touches F avec **fn** (fn + F2 pour le mode SCENE).
6. **Enttec DMX USB Pro** : reconnu par macOS sans pilote, il apparaît dans la liste BOITIER sous le nom `/dev/cu.usbserial-...`.

Le fichier « A LIRE - premier lancement.txt » du .dmg reprend ces étapes pas à pas.

**La barre du haut** :
- 1re ligne : la carte son et son vu-mètre à gauche (un clic dessus ouvre les réglages du son), puis **LUMIÈRES...**, **SPOUT** (Windows), **MODE SCÈNE**, **VÉRIF** et **RÉGLAGES...**.
- 2e ligne : le tempo (MANUEL / AUTO / LINK, BPM, TAP, TEMPS 1, les 4 temps), puis **DROPS...**, **MIDI...**, **VERROU**, **/2** et **x2**.
- **RÉGLAGES...** ouvre une seule fenêtre à onglets : SON, PADS MIDI, DROPS, SETLIST, TÉLÉPHONE, LUMIÈRES, À PROPOS. Les anciennes fenêtres ENTRÉE AUDIO, SETLIST et TÉLÉPHONE y sont rangées. Échap la ferme.

**Écran de vérification** : au démarrage, Prism Live affiche une page **VÉRIFICATION** avec un voyant vert, orange ou rouge pour chaque point : entrée audio et son reçu, tempo (LINK trouvé ?), boîtier DMX et adresses, contrôleur MIDI et pads appris, projecteur, looks et setlist, FLASH SAFE. Les boutons ENTRÉE AUDIO... et LUMIÈRES... permettent de corriger tout de suite, puis **C'EST PARTI**. Tu peux la rouvrir à tout moment avec le bouton **VÉRIF** de la barre du haut, ou décocher « AFFICHER À CHAQUE DÉMARRAGE ».

**Sauvegarde automatique** : Prism Live garde tout seul tous les réglages : looks, lumières, pads MIDI, drops, mapping, tempo. Il enregistre toutes les 20 secondes et à la fermeture, puis rouvre la dernière session au démarrage.

---

## 2. Le son : entrée audio

Prism n'envoie aucun son : il **écoute** la musique pour réagir (kick, charleys, énergie, tempo).

> **Premier lancement** : un assistant en français s'ouvre (carte son avec vu-mètre, tempo, vidéoprojecteur, lumières et contrôleur, puis un résumé). Il ne revient plus ensuite ; le bouton **ASSISTANT...** de la page VÉRIF le rouvre. Sa dernière page reprend les pastilles de VÉRIF et dit « C'EST PRÊT » ou « PRESQUE PRÊT : 1 PROBLÈME ».

1. Branche une sortie de la table (REC, BOOTH ou une sortie ligne libre) sur l'entrée de ta carte son.
2. Clique sur le nom de la carte en haut à gauche (ou **RÉGLAGES... > SON**) : la page est en français (PILOTE, CARTE SON, ENTREES « 1 + 2 », vu-mètre). Les réglages complets de JUCE (en anglais : fréquence, tampon) sont derrière **AVANCE**. Le **contrôleur MIDI** s'active aussi derrière AVANCÉ (voir la section 7).
3. Le vu-mètre en haut à droite bouge, et l'indication **PAS DE SIGNAL** disparaît.
   - **Carte son débranchée pendant le set** (câble tiré, faux contact) : la barre affiche en rouge **CARTE SON PERDUE : nom (REBRANCHE-LA)**. Prism n'écoute pas le micro du PC à la place (il fausserait le tempo). Rebranche la carte : Prism la reprend tout seul en 3 secondes environ, sans relancer.
4. Dans le panneau **LISTEN** de Prism, les voyants **KICK** et **HATS** clignotent avec la musique.
   - S'ils réagissent trop ou pas assez, règle **SENS** (panneau REACT), ou laisse Prism le faire : **CALIBRER (10 S)** ci-dessous.
5. **CALIBRER (10 S)** (RÉGLAGES... > SON, sous le texte KICKS / MIN) : en début de soirée, lance un morceau typique de ton set, avec un kick régulier, attends que le tempo soit sûr (« CALÉ » en AUTO, ou tempo réglé à la main / Link), puis clique. Prism écoute 10 s, rejoue ce passage avec chaque valeur de SENS et garde celle qui trouve le plus de kicks sur les temps sans en voir à côté. Il affiche par exemple « SENS réglé à 50 % (21 kicks sur 21 temps) ». Sur un break, un breakbeat ou sans son, il le dit et ne change rien.
   - Bon à savoir : la détection s'adapte déjà au volume. Sur le banc d'essai (17 boucles, à 3 volumes), CALIBRER garde 50 % presque partout ; il descend à 35 % sur un mix très écrasé où le kick est noyé (faux kicks divisés par 2). C'est donc surtout une vérification rapide, qui corrige SENS quand il le faut.
6. **SYNCHRO : AVANCE IMAGE / AVANCE LUMIÈRES** (RÉGLAGES... > SON, sous CALIBRER) : si l'image ou les lumières tombent juste après le kick, monte l'avance par pas de 10 ms jusqu'à ce que le flash tombe pile avec le son (pour commencer : image 60 ms, lumières 30 ms ; avec un vidéoprojecteur, souvent plus pour l'image). Prism montre alors les kicks réguliers et les temps en avance. Il n'anticipe que quand le kick tombe pile sur les temps depuis 4 temps : dans un break, un seul flash de trop au plus. Les kicks hors des temps (roulements) restent montrés dès qu'ils sont entendus. 0 ms = comme avant. Réglage gardé avec le show.

---

## 3. Le tempo

Choisis la source dans la 2e ligne de la barre LIVE.

| Source | Quand | Comment |
|---|---|---|
| **LINK** | rekordbox (ou Ableton, Traktor) sur le même réseau | Dans rekordbox : mode **Performance**, active **LINK**. L'ordinateur de rekordbox et celui de Prism doivent être sur le même wifi ou le même câble réseau (ou être le même ordinateur). La barre affiche « LINK : 1 APPLI ». Le tempo et les mesures suivent rekordbox. |
| **AUTO** | vinyles, table sans Link | Prism détecte le tempo dans le son (« SON 128.0 CALE »), au centième de BPM, en 4 à 5 secondes ; un BPM rond (128 et pas 127,98) est gardé quand il est tout près. Les temps se calent sur le kick, pas sur la basse. Pendant un break sans kick, l'horloge garde sa cadence (jusqu'à 30 s) et reprend au drop. Si le tempo trouvé est le double ou la moitié du vrai, utilise **/2** ou **x2**. Puis frappe **TEMPS 1** (touche Entrée) sur le premier temps d'une mesure. Le kick est reconnu dans tous les modes (MANUEL et TAP compris), pas la basse. Si aucun kick n'est reconnu alors que la musique joue fort, les lumières battent sur le tempo (secours). **RÉGLAGES > SON** montre ce que Prism entend (niveau, kicks par minute, tempo) et **ENREGISTRER 30 S** garde un WAV de l'entrée (Documents > RAVIE Prism Live > Enregistrements) à envoyer si la détection se trompe. Bouton SENS : 50 % conseillé. |
| **MANUEL** | tout le reste | BPM à la souris (double-clic pour taper une valeur), **-** et **+**, **TAP** (barre d'espace ou pad MIDI) sur chaque temps, **TEMPS 1** (Entrée) sur le « 1 ». |

Les 4 points à droite du BPM montrent les temps de la mesure : le premier doit s'allumer sur le « 1 » de la musique.

---

## 4. Les visuels

- **Scènes** : panneau SCENE, ou touches **MAJ + 1 à 0** (sans MAJ, les chiffres lancent les LOOKS), **Z** pour FRACTAL, **X** pour BOUNCE, **R** pour RUBANS, **V** pour FAISCEAUX. **A** active AUTO, qui change de scène toutes les N mesures (ou à chaque drop avec ON DROP). Au contrôleur MIDI, les notes C à B choisissent aussi une scène si **NOTES NON APPRISES = SCENES** est allumé dans la page MIDI (voir la section 7).
- **FRACTAL** (nouvelle scène) : on plonge sans fin dans une forme fractale (ensemble de Julia). Ce qu'il faut vérifier :
  - le zoom ne s'arrête jamais et ne devient jamais flou ou « pixelisé », même après plusieurs minutes (la boucle est exacte : l'image redevient identique à elle-même un cran plus loin) ;
  - aucun saut visible pendant le zoom, hors changement de forme ;
  - le zoom accélère avec les basses et sur le kick, les filaments s'épaississent avec les basses et scintillent avec les aigus, les couleurs suivent la palette (essaie MULTI) ;
  - la forme change toutes les 16 mesures et à chaque drop (6 formes : éclairs, fleurs, spirales, lapin, hippocampes, étoiles) ;
  - SPEED règle la vitesse du zoom, TRAILS laisse des traînées dans le sens du zoom ; FRACTAL se range dans un look comme les autres scènes et passe dans le tour d'AUTO ;
  - en plein écran 1080p, l'image reste fluide (c'est la scène la plus gourmande pour la carte graphique : si ça saccade sur le PC du set, dis-le moi).
  - une ancienne session réglée sur AUTO reste sur AUTO.
- **BOUNCE** (nouvelle scène, touche **X**) : un logo qui rebondit sur les bords de l'écran, comme l'économiseur d'écran des vieux lecteurs DVD. Le réglage **BOUNCE** du panneau TEXT choisit ce qui rebondit : **LOGO** (logo RAVIE avec un disque vinyle), **TEXT** (le texte de la LIGNE en cours) ou **IMAGE** (l'image, le clip ou la caméra en cours). Ce qu'il faut vérifier :
  - en quelques dizaines de secondes, il passe partout sur l'écran (il ne refait pas toujours la même diagonale) ;
  - l'objet ne sort jamais de l'écran et change de couleur à chaque rebond (couleurs de la palette ; essaie MULTI) ;
  - sa vitesse suit le tempo (plus rapide à 150 BPM qu'à 120), il fait un petit bond en avant et grossit sur chaque kick ; SPEED le rend plus lent ou plus rapide ; TRAILS laisse des échos derrière lui ;
  - au drop, il change de couleur et sa trajectoire suivante vise un coin : quand il touche le coin, des ondes et des rayons arc-en-ciel partent du coin et le logo passe en arc-en-ciel ;
  - en mode TEXT avec un texte long, le texte reste lisible et a la place de voyager ; en mode IMAGE, une photo prise en hauteur s'affiche droite ;
  - BOUNCE se range dans un look (avec son réglage LOGO / TEXT / IMAGE) et passe dans le tour d'AUTO ; une ancienne session en AUTO reste en AUTO.
  - Pas de note MIDI pour BOUNCE (les 12 notes sont déjà prises) : passe par un LOOK sur un pad.
- **RUBANS** (nouvelle scène, touche **R**) : des rubans de lumière ondulent en rythme, gonflent avec les basses et se resserrent au drop. Ils prennent les couleurs de la palette ; TRAILS allonge les traînées.
- **FAISCEAUX** (nouvelle scène, touche **V**) : des faisceaux de lumière dans la fumée. **Avec des lumières DMX déclarées** (page Lumières), chaque faisceau suit un vrai appareil : position sur le pont, angle des lyres (pan), couleur et niveau, strobe compris. Sans lumières, la scène invente 6 faisceaux qui balaient en rythme. À vérifier : bouger une lyre (TESTER, ou trajectoire CERCLE) et voir le faisceau correspondant bouger à l'écran.
- **LASERS** (réglage **LASERS** du panneau TEXTE, mémorisé dans chaque look) : la figure de la scène LASERS. **AUTO** change de figure toutes les 4 mesures et au drop ; **ÉVENTAIL**, **4 TÊTES**, **CROISEMENT**, **NAPPE** ou **TUNNEL** garde cette figure (le drop change seulement sa couleur), sans extinction entre deux phrases.
- **TRANSITION** (panneau SCENE, mémorisée dans chaque look) : comment on passe d'une scène ou d'un look à l'autre. **COUPE** coupe net ; **FONDU TEMPS** fondu sur un temps (par défaut) ; **FONDU MESURE** sur une mesure ; **VOLET** volet ; **IRIS** la nouvelle image s'ouvre depuis le centre ; **FLASH** éclair blanc (adouci avec FLASH SAFE). Les fondus sont calés sur le tempo. Au drop, toujours une coupe nette (la transition de drop fait déjà le spectacle).
- **Palette** : touche **P**. **HUE** tourne toutes les couleurs, **FADE** fait un fondu au noir.
- **BANDS** (panneau REACT, sur toutes les scènes) : chaque bande de fréquences agit à sa façon. Les **basses** gonflent et zooment l'image, les **médiums** font tourner les couleurs, les **aigus** ajoutent des étincelles. 0 % coupe cet effet ; BANDS est mémorisé dans les looks.
- **Transition de DROP** : à chaque drop de la page DROPS (détecté ou lancé à la main), l'image fait un zoom brusque avec une onde de choc lumineuse qui part du centre, puis retombe en une mesure environ. Avec FLASH SAFE, l'onde est plus douce.
- **MOSAIC** (panneau IMAGE FX, choix IMAGE FX = MOSAIC, scène IMAGE) : ton image ou ton logo répété en grille de petites vignettes. Réglages sur la ligne MOSAIC :
  - **GRID** : BEAT change la grille en rythme sur les kicks (2×2, 4×4, 8×8, 4×4...) et revient à 2×2 au drop. SPEED choisit le rythme : toutes les 4 kicks (bas), toutes les 2 (milieu) ou à chaque kick (haut). 2×2 à 8×8 fixent la grille.
  - **MOUVEMENT** : FIXE immobile, DÉFILE les lignes défilent en sens opposé, TOURNE chaque vignette tourne d'un quart de tour au début de chaque mesure (en damier), VAGUE une vague de zoom part du centre à chaque temps.
  - **MIRROR** : les vignettes voisines se reflètent, comme dans un kaléidoscope.
  - Sur le kick, quelques vignettes s'allument ; les médiums colorent quelques vignettes aux couleurs de la palette. BANDS et la transition de DROP s'appliquent par-dessus. MIX passe maintenant aussi par MOSAIC. GRID, MOVE et MIRROR sont mémorisés dans les looks.
- **CLIPS VIDÉO** (panneau IMAGES / CLIPS) : mets tes clips **MP4 ou MOV** dans le dossier d'images, à côté des photos. Ils se mélangent aux images (même ordre par nom de fichier, mêmes CHANGE, SHOW, IMAGE FX, OVERLAY). Les vignettes des clips ont un ▶ et leur durée. La lecture d'un clip prend quelques secondes (« LECTURE 2/5 40 % » à côté du nom du dossier) : prépare le dossier avant la soirée. Chaque clip est gardé en 854 px, 30 images/s, **30 secondes au plus** (au-delà, seul le début est gardé). Ligne **CLIPS** :
  - **SPEED** : TEMPO (vitesse normale qui pompe sur chaque kick, ralenti quand le kick s'arrête, accélère avec la montée du break), 1X, 1/2X, 2X, ou BOUNCE (une mesure en avant, une en arrière).
  - **CUT** : saut à un autre moment du clip sur chaque KICK, chaque temps (BEAT), chaque mesure (BAR) ou toutes les 4 mesures. OFF : le clip se déroule normalement.
  - **Au drop**, le clip repart du début en négatif pendant un temps (un seul coup adouci avec FLASH SAFE).
  - **TINT** : repeint les images et les clips aux couleurs de la palette (celles des lumières). Marche aussi sur les photos.
  - Tous les IMAGE FX marchent sur les clips (KALEIDO, GLITCH plus fort sur les basses, MOSAIC...). **TRAILS** donne des traînées psychédéliques sur les clips.
  - **Calque** : le menu à côté d'OVERLAY choisit le mélange avec la scène. BOX : dans un cadre (SIZE). SCREEN : le clip en plein écran ajouté à la scène (lasers sur de la fumée...). MASK : la scène n'apparaît qu'à travers les parties claires du clip.
  - SPEED, CUT, TINT et le mélange sont mémorisés dans les looks.
- **SOUS-DOSSIERS PAR LOOK** : range tes images et clips en sous-dossiers dans le dossier choisi (par ex. `PAYSAGES`, `DESSINS ANIMÉS`). Tout est chargé au départ (racine puis sous-dossiers par ordre alphabétique, 16 sous-dossiers et 200 fichiers au plus ; la limite mémoire de ~1,2 Go pour les clips reste commune). Menu **SOUS-DOSSIER** (panneau EFFETS IMAGE, entre CADRAGE et AFFICHAGE) : **TOUS** = tout le dossier (comme avant), sinon le diaporama ne tourne que sur ce sous-dossier. Le réglage est mémorisé dans chaque look : changer de look change de vidéos instantanément, aussi avec LOOKS AUTO, la setlist, le téléphone et les pads. Les vignettes des autres sous-dossiers sont assombries ; un clic dessus les montre quand même jusqu'au prochain changement. Un look retrouve son sous-dossier par son nom, même si tu en ajoutes d'autres. À tester : 2 sous-dossiers, look 1 sur l'un, look 2 sur l'autre, passer de l'un à l'autre en plein écran.
- **COULEUR et FLOU** (panneau IMAGE FX / OVERLAY, sous la ligne CLIPS) : filtres des images, des clips et de la caméra (aussi sur le calque, jamais sur le logo).
  - **COULEUR** : OFF, **N&B**, **SEPIA**, **NEGATIF** (permanent, en plus du négatif du drop), **DUOTONE** (ombres et clairs aux deux couleurs de la palette). **SAT** : 0 % = gris, 100 % = normal, 200 % = couleurs poussées. **CONTRAST** : 100 % = normal.
  - **FLOU** : **MOUVEMENT** (traînée de mouvement qui tourne lentement, plus longue quand la musique pousse), **KICK** (flou radial qui aspire vers le centre sur chaque kick), **BASS** (flou doux qui respire avec les basses). **BLUR** règle la force (0 % = net). Le flou s'applique à la scène IMAGE.
  - À tester : chaque effet sur un clip et sur la caméra, BLUR à 100 % en plein écran 1080p (fluidité), et que tout se mémorise dans un LOOK et s'automatise dans Ableton.
  - Windows lit le MP4 (H.264) sans rien installer. Les vidéos d'iPhone en HEVC demandent l'extension « HEVC Video Extensions » du Microsoft Store (ou exporte-les en H.264). Sur Mac, tout ce que QuickTime lit marche.
- **CAMERA EN DIRECT** (panneau IMAGES / CLIPS, bouton **CAMERA** et menu de la caméra à droite) : une webcam, ou une **carte d'acquisition HDMI / USB** (elle se présente comme une webcam : caméra, console, autre PC...), remplace les images du dossier dans la scène IMAGE et dans le calque, avec tous les effets (IMAGE FX, TINT, SCREEN / MASK, TRAILS, négatif au drop). Le menu choisit la caméra (la liste se met à jour toute seule quand on en branche une). À côté du nom du dossier : « CAM 30 IMG/S » quand l'image arrive, « PAS DE SIGNAL » sinon.
  - **CUT** fige l'image et ne la renouvelle qu'à chaque coupe (kick, temps, mesure) : effet stop-motion au rythme. SPEED ne s'applique pas (on ne peut pas accélérer le direct).
  - CAMERA est mémorisé dans les looks : un look peut passer en direct, le suivant revenir aux clips.
  - **Mac** : la première fois, macOS demande l'autorisation d'utiliser la caméra. Si tu as refusé : Réglages Système > Confidentialité et sécurité > Caméra > RAVIE Prism Live.
  - Dans le VST3 (Ableton), la caméra marche sous Windows seulement. L'export MP4 ne contient pas la caméra (il montre les images du dossier à la place).
- **Raccourcis clavier** (ils marchent partout dans la fenêtre principale, mode SCENE compris) :
  - **1 à 8** : LOOKS de la banque en cours (A : 1 à 8, B : 9 à 16 ; un look vide affiche « VIDE » et ne change rien) ; **9** : banque A / B ; **0** : LOOK OFF ; en AZERTY, ce sont les touches & é " ' ( - è _ ç à, sans MAJ ; le pavé numérique marche aussi ;
  - **MAJ + 1 à 0** : scènes (comme avant) ; **Z** : scène FRACTAL ; **X** : scène BOUNCE ; **A** : AUTO ; **P** : palette suivante (MAJ+P : précédente) ;
  - flèches gauche / droite : SPEED (avec MAJ : SENS) ;
  - flèches haut / bas : INTENSITY (avec MAJ : TRAILS) ;
  - **Espace** : TAP ; **Entrée** : TEMPS 1 ;
  - **T** : texte ;
  - **O** : calque (logo) ;
  - **R** : RUBANS ; **V** : FAISCEAUX ; **H** : une bouffée de fumée de 5 s (Prism Live) ;
  - **F** : plein écran ;
  - **M** : mapping ;
  - **B** : blackout des lumières (aussi depuis la fenêtre Lumières) ;
  - **N** : setlist, étape suivante (MAJ+N : précédente) ; sans setlist : look mémorisé suivant (MAJ+N : précédent) ;
  - **L** : LOOKS AUTO, marche / arrêt (Prism Live ; Ctrl+L reste le verrou du clavier) ;
  - **F2** : mode SCENE (entrer et sortir) ;
  - **F11** (Mac : Cmd+Ctrl+F) : fenêtre de contrôle en vrai plein écran, sans barre de titre ni barre des tâches. F11 à nouveau pour revenir (sur Windows, passer à une autre appli avec Alt+Tab le quitte aussi).
- **Images par seconde** : en haut à droite de la vue, à côté de la scène (ex. `FRACTAL  60 I/S`), le nombre d'images réellement affichées : celles du plein écran s'il est ouvert. 60 sur un écran à 60 Hz = parfait.
- **LOOKS** : un look mémorise l'ensemble des réglages visuels. **16 looks en 2 banques** : dans Prism Live, les 16 sont visibles d'un coup (1 à 8 en haut = banque A, 9 à 16 en bas = banque B), comme en mode SCÈNE et sur le Launchpad ; dans le plug-in, boutons **A** et **B** à gauche de la rangée LOOKS. Dans Ableton, deux paramètres : LOOK BANK et LOOK (les automations faites avec 8 looks restent bonnes).
  - Clic sur un emplacement vide : mémorise.
  - Clic sur un emplacement plein : rappelle.
  - Clic droit : mémoriser à nouveau ou effacer.
  - **OFF** reprend la main.
  - **Aperçu** (Prism Live, à droite du panneau VISUAL) : l'image du look suivant (l'étape suivante de la setlist, sinon le look suivant), ou du look **survolé** par la souris dans la rangée LOOKS. Rien ne part au projecteur : on vérifie avant d'envoyer.
- **FLASH SAFE** (panneau STAGE, activé par défaut) : jamais plus de 3 flashs de lumière par seconde, pour les visuels comme pour les lumières DMX. Laisse-le activé en public : c'est une protection contre les crises d'épilepsie photosensible.

### LOOKS AUTO (les looks s'enchaînent tout seuls)

À droite de la rangée LOOKS : bouton **LOOKS AUTO** et, dessous, la durée (**4, 8, 16 ou 32 MESURES**, ou **AU DROP**). Aussi touche **L** et pad MIDI **LOOKS AUTO (MARCHE / ARRÊT)**.

- Prism passe au look mémorisé suivant toutes les N mesures, toujours sur un « 1 », et à chaque drop. Même réglage et même grille que **AUTO** des scènes (AUTO TOUS LES) : si les deux sont sur 8 MESURES, look et scène changent sur la même mesure. Juste après un drop ou la mise en marche, un look reste au moins la moitié de la durée. Les emplacements vides sont sautés ; les deux banques (1 à 16) y passent, puis on reboucle.
- S'il n'y a aucun look en cours au moment d'allumer, le premier look mémorisé part tout de suite.
- Chaque changement utilise la **TRANSITION** du look qui arrive (fondu, volet...). Les lumières suivent le look, avec leur fondu.
- Avec un **LOOK DU DROP** (fenêtre DROPS) : au drop, ce look passe pendant sa durée, puis LOOKS AUTO repart sur le look qui suit celui d'avant le drop. Sans look du drop : le drop fait simplement passer au look suivant.
- **AU DROP** : on ne change de look qu'aux drops.
- **Reprendre la main** : choisir un look à la main (clic, pad, Launchpad, mode SCÈNE, téléphone, setlist N, OFF, ÉDITER, LOOK SUIVANT) arrête LOOKS AUTO ; le message « LOOKS AUTO : ARRÊTÉ » s'affiche. Rallume avec L.
- Pendant LOOKS AUTO, l'aperçu montre le look qui va arriver (« ENSUITE : LOOK 5 (AUTO, DANS 3 MES.) ») et l'image affiche « AUTO LOOK 2 > ... ». En mode SCÈNE, la ligne d'état indique LOOKS AUTO.
- Ne pas confondre avec **AUTO** (touche A), qui change de **scène** à l'intérieur d'un look : les deux marchent ensemble.
- LOOKS AUTO et sa durée sont gardés d'un lancement à l'autre.

À vérifier : mémorise 3 looks (par exemple 1, 2 et 9), LOOKS AUTO sur 4 MESURES, tempo à 120 : le look change toutes les 8 secondes, sur le « 1 », 1 > 2 > 9 > 1. Clique un look : LOOKS AUTO s'éteint.

### Setlist (enchaînement de looks)

1. **RÉGLAGES... > SETLIST** : **AJOUTER** des étapes. Pour chacune, choisis un LOOK et donne-lui un nom (INTRO, MONTEE, DROP 1...). Ensuite **MONTER** et **DESCENDRE** pour l'ordre, **Y ALLER** (ou double-clic) pour sauter à une étape.
2. Pendant le set, la **touche N** (MAJ+N : précédente), le pad MIDI **SETLIST SUIVANT**, le bouton **SUIVANT** du mode SCENE ou du téléphone lancent l'étape suivante. Prism s'arrête à la dernière étape. Une étape sur un look vide ne change rien : la page VERIF le signale.
3. **Sans setlist** (liste vide), ces mêmes boutons PRÉC / SUIVANT, la touche N et les pads passent au **look mémorisé** précédent / suivant (en boucle, les vides sont sautés). Le téléphone et le mode SCÈNE affichent alors « PAS DE SETLIST : LOOKS MÉMORISÉS » et le look qui vient.

### Mode SCENE (pour jouer dans le noir)

Bouton **MODE SCENE** ou touche **F2**. L'interface est remplacée par de gros boutons contrastés :
- le look en cours en très grand, le BPM et les temps de la mesure (le « 1 » en rouge) ;
- la setlist : étape en cours, la suivante en orange, et les gros boutons **< PREC** et **SUIVANT >** (sans setlist : look mémorisé précédent / suivant) ;
- les 16 LOOKS sur 2 rangées et OFF (un look vide est grisé), avec à droite l'**aperçu** du look suivant ;
- **BLACKOUT**, **STROBE** et **FUMEE** (tant que tu appuies), **DROP**, **TAP**, **TEMPS 1** ;
- en bas, l'état : son, DMX, FLASH SAFE, drops.

**QUITTER** (ou F2) revient à l'interface complète. Tous les raccourcis clavier restent actifs dans ce mode.

> SPOUT : en mode SCENE, l'aperçu des visuels est arrêté. Si l'image part en Spout sans plein écran ouvert, elle se met en pause (le bouton affiche **SPOUT : PAUSE**, la ligne d'état du mode SCENE le rappelle). Ouvre le plein écran (touche F) pour qu'elle reparte.


### Télécommande sur téléphone

1. Le téléphone et le PC doivent être sur le **même wifi** (ou le PC en partage de connexion).
2. **RÉGLAGES... > TÉLÉPHONE**, puis **ACTIVER LA TÉLÉCOMMANDE**. Le code à 4 chiffres s'affiche en grand à côté du QR code. Un **QR code** s'affiche : scanne-le avec l'appareil photo du téléphone, la page s'ouvre directement (code compris). Sinon tape l'adresse affichée à côté, par exemple `http://192.168.1.20:8080/?code=4821`. L'adresse de la box (souvent **192.168.x.x**) est proposée en premier ; les cartes réseau virtuelles (WSL, Hyper-V, Docker, VirtualBox) et les VPN sont écartées. Si le PC a plusieurs adresses, **ADRESSE SUIVANTE** fait passer le QR code à la suivante. Ajoute ensuite la page à l'écran d'accueil pour la retrouver.
3. La page reprend le mode SCENE : look en cours, BPM, setlist (PREC / SUIVANT ; sans setlist : look mémorisé précédent / suivant), les 16 LOOKS (banques A et B), OFF, TAP, TEMPS 1, BLACKOUT, STROBE (tant que le doigt reste appuyé), DROP et **FUMEE** (une bouffée de 5 s). Dernière rangée : **BOULE** (lyres sur la boule, appui = marche / arrêt), **LASER** (le coupe / le relance), **FLASH G** et **FLASH D** (tant que le doigt reste appuyé).
   - **MESSAGE** : tape un texte (60 caractères), puis **10 S**, **30 S** ou **FIXE** : il s'affiche en grand par-dessus l'image du projecteur (« JOYEUX ANNIVERSAIRE JULIE »). **X** l'efface. Sécurité : si le téléphone perd le wifi ou se met en veille pendant un STROBE, le strobe s'arrête tout seul au bout d'une seconde.
4. Le **code** à 4 chiffres empêche un autre téléphone du wifi de prendre la main. **NOUVEAU CODE** en tire un autre. Après 5 codes faux, le téléphone qui essaie est bloqué 1 minute (puis 2, 4...) : impossible de deviner le code au hasard sur le wifi d'un club. Après un NOUVEAU CODE, l'ancienne page affiche « CODE REFUSE » : rescanne le QR code.
5. La télécommande se rallume toute seule au démarrage suivant si elle était activée.

> Au premier lancement, Windows demande d'autoriser Prism Live sur le réseau : accepte, au moins sur les réseaux privés. Sur le wifi d'un club, l'isolation entre appareils peut bloquer la page : passe alors par le partage de connexion du téléphone.

---

## 5. Le vidéoprojecteur : plein écran et mapping

1. Branche le projecteur en HDMI et règle Windows en **Étendre** ces affichages (touche Windows + P).
2. Panneau **STAGE**, liste **SCREEN** : choisis l'écran du projecteur, puis **PLEIN ECRAN** (ou touche **F**). Pour fermer : Échap, F ou double-clic.
3. **Mapping (4 coins)**, pour projeter de biais sur un mur, un écran tendu ou une face de structure :
   - Touche **M**, dans la fenêtre du plein écran ou dans la fenêtre principale tant que le plein écran est ouvert : une grille et 4 poignées apparaissent.
   - Attrape un coin à la souris et pose-le sur le coin de ta surface. Le coin sélectionné est rose.
   - **Flèches** : ajustement au pixel (10 pixels avec MAJ). **TAB** : coin suivant. **R** : remise à zéro.
   - **M** ou **Échap** termine le réglage. Tout ce qui est en dehors de la surface reste noir.
   - Le mapping n'agit que sur le projecteur : l'aperçu dans l'appli et l'export vidéo restent droits.
   - Cette version gère **une seule surface** (4 coins). Pour plusieurs faces (cube) ou une grille de déformation, demande la version suivante.
4. **Sortie SPOUT** (Windows seulement ; OBS, Resolume, TouchDesigner, MadMapper) : bouton **SPOUT** dans la 1re ligne de la barre LIVE. Il passe à **SPOUT ON** et Prism devient une source Spout nommée **Prism Live**.
   - Resolume, TouchDesigner, MadMapper : la source apparaît directement dans leur liste Spout.
   - OBS : installe le plugin gratuit « Spout2 Plugin for OBS », puis ajoute une source **Spout2 Capture** et choisis Prism Live.
   - L'image envoyée est celle qui est affichée : la fenêtre de Prism, ou le plein écran quand il est ouvert (avec le mapping s'il est actif). Pour du 1920x1080, ouvre le plein écran sur un écran en 1080p.
   - **SPOUT : ERREUR** : la carte graphique refuse le partage (pilote trop ancien ?). Coupe puis rallume SPOUT après avoir mis à jour le pilote.
   - **NDI** (envoi par le réseau vers un autre PC) n'est pas inclus : sa bibliothèque n'est pas libre de diffusion. Si tu en as besoin, OBS peut relayer l'image Spout en NDI avec son plugin NDI.

---

## 6. Les lumières DMX

### 6.1 Brancher le boîtier Enttec DMX USB Pro

1. Branche l'Enttec en USB. Windows installe en général tout seul le pilote **FTDI**.
2. Vérifie dans le **Gestionnaire de périphériques**, rubrique *Ports (COM et LPT)* : il doit y avoir un « USB Serial Port (COMx) ».
   - S'il n'apparaît pas, installe le pilote **FTDI VCP** depuis le site de FTDI.
   - Puis, dans *Contrôleurs de bus USB* > *USB Serial Converter* > *Propriétés* > *Avancé*, coche **Charger VCP** (Load VCP), débranche et rebranche le boîtier.
3. Câblage : sortie DMX de l'Enttec (XLR 5 broches), puis appareil 1, appareil 2, etc. en chaîne.
   - Adaptateur 5 vers 3 broches si tes appareils sont en XLR 3.
   - Si possible, mets un **bouchon DMX** (terminaison 120 ohms) sur la sortie DMX du dernier appareil.

### 6.2 Choisir le boîtier dans Prism

1. Clique **LUMIERES...** dans la barre LIVE.
2. Dans la liste **BOITIER**, choisis le port COM de l'Enttec. Le bouton **R** relit la liste si tu as branché le boîtier après l'ouverture de la fenêtre.
3. L'état affiche environ **40 TRAMES/S** : le DMX part.
   - **SIMULATEUR** n'envoie rien : le visualiseur montre ce que les lumières feraient, pratique pour préparer sans matériel.

### 6.3 Déclarer les appareils (patch)

Sur chaque appareil, mets-le en mode DMX et règle son **adresse** (affichée d001, A001...) ainsi que le **nombre de canaux**, d'après son manuel.

Tant qu'aucun appareil n'est ajouté, la page affiche un accueil avec **AJOUTER UN APPAREIL...** et trois **kits** tout prêts (4 PAR LED ; 4 PAR + 2 LYRES + STROBE ; 2 LYRES + LASER + HAZER). Un kit ajoute les appareils d'un coup, aux adresses qui se suivent : il reste à changer le profil ou l'adresse de ceux qui diffèrent. Ensuite :

1. **AJOUTER...** et choisis le profil : PAR LED RGB 3/7 CH, PAR LED RGBW 8 CH, PAR LED RGBWA+UV 6/10 CH, LYRE SPOT 11 CH, LYRE WASH RGBW 14 CH, LASER DMX 7 CH, STROBE 2 CH ou DIMMER 1 CH.
2. Prism propose l'adresse libre suivante. Corrige **ADRESSE DMX** pour qu'elle corresponde à celle réglée sur l'appareil. Une adresse en **rouge** chevauche un autre appareil.
3. **TESTER** : l'appareil sélectionné passe en blanc plein et clignote. Une lyre se met au centre, un laser s'allume. Tu repères ainsi lequel est lequel, même pendant un blackout.
4. Lyres :
   - **PAN REPOS** et **TILT REPOS** : position de base, par exemple vers la piste ;
   - **MIROIR** : lyre montée à l'envers, ou pour faire des symétries.
5. **Appareil absent de la liste** : **PROFILS...**, **NOUVEAU (COPIE)...** (copie d'un profil proche), puis un canal par ligne, dans l'ordre du manuel, et **ENREGISTRER**.
   - Les rôles s'écrivent en clair : DIMMER, ROUGE, VERT, BLEU, BLANC, AMBRE, UV, STROBE, PAN, PAN FIN, TILT, TILT FIN, VITESSE, ROUE COULEURS, GOBO, LASER MODE...
   - **FIXE 0** est un canal toujours à 0.
   - **STROBE 10** indique où commence la plage strobe.
   - **LASER MODE 200** est la valeur qui allume le laser en mode DMX.
   - Une **plage** limite un canal à ce que dit le manuel : **LASER X 0-127** (sur beaucoup de lasers, 128-255 lance un mouvement automatique), **LASER TAILLE 0-63**. Pour **LASER MOTIF**, **LASER COULEUR**, **ROUE COULEURS** et **GOBO**, **/N** donne le nombre de positions dans la plage : **LASER MOTIF 0-255 /32** = 32 motifs répartis de 0 à 255. Sans /N : 16 motifs, 8 couleurs, 8 gobos.
   - **REPOS=n** sur un canal STROBE : la valeur envoyée hors strobe, pour les appareils dont l'obturateur est fermé à 0 (ex. **STROBE 16-255 REPOS=11**).
   - **AUTO=n SON=n** sur le canal LASER MODE : les valeurs des programmes intégrés du laser (voir la ligne LASER, PILOTE).
   - **IMPORTER...** (page PROFILS) : un fichier d'appareil **QLC+ (.qxf)**. Sur **open-fixture-library.org**, cherche ton appareil puis *Download* > *QLC+ 4.12* : Prism crée un profil par mode (intensité, couleurs, pan / tilt, roues, strobe et obturateur, vitesse, fumée reconnus ; le reste à FIXE). Vérifie ensuite chaque canal avec le manuel, comme pour un profil fait à la main.
   - **Laser BoomToneDJ KUB 1500 RGB** : profil fourni **LASER BOOMTONE KUB 1500 RGB 12 CH** (mode DMX : interrupteur 10 sur ON, adresse sur les interrupteurs 1 à 9). D'après le manuel (p. 9-10) : CH1 mode (60 = DMX), CH2 motifs groupe A, CH3 motifs groupe B (laissé à 0), CH4 rotation (0-127), CH5 et CH6 rotations gauche/droite et haut/bas (laissées à 0), CH7 et CH8 position (0-127), CH9 taille (0-63), CH10 dessin progressif et CH11 balayage/points (laissés à 0), CH12 couleur. Programmes intégrés : **AUTO=105** (animation automatique), **SON=190** (animation au son). Le manuel en ligne est mal lisible : avec **TESTER** et le tableau UNIVERS DMX, vérifie chaque canal ; si un canal ne fait pas ce qui est écrit, **PROFILS... > NOUVEAU (COPIE)...** depuis ce profil et corrige la ligne (par exemple **LASER COULEUR 0-255 /7** si ton laser a 7 couleurs, ou **FIXE 0** remplacé par **LASER MOTIF 0-255** sur CH3 pour essayer le groupe B). Il prend 12 canaux : laisse 12 adresses libres après lui (sinon l'adresse passe en rouge).
   - Les valeurs des profils fournis sont génériques. Vérifie dans le manuel de chaque appareil le **canal strobe**, la **roue de couleurs**, les **gobos** et le **mode DMX du laser**, et adapte le profil si besoin.

Le tableau **UNIVERS DMX (512 CANAUX)** montre en direct la valeur de chaque canal : c'est l'outil idéal pour vérifier qu'un appareil reçoit bien ce qu'on attend.

### 6.4 Ambiances et réglages

- **AMBIANCE** :
  - **AUTO** alterne PULSE et CHASE toutes les 8 mesures, avec STROBE DROP sur les drops et CALME sans kick ;
  - on peut aussi forcer PULSE, CHASE, STROBE DROP, CALME ou **GAUCHE-DROITE** : les groupes GAUCHE et DROITE s'allument chacun leur tour, un temps sur deux, aux 2 couleurs de la palette (les autres groupes pulsent ; sans groupes, un appareil sur deux).
- **Fondu entre looks** : quand on change de look, les lumières (position des lyres, couleurs, niveaux) suivent la **TRANSITION** du look : FONDU TEMPS, VOLET et IRIS en un temps, FONDU MESURE en une mesure, COUPE et FLASH tout de suite. Au drop, toujours une coupe nette.
- **PAR LOOK** : une ambiance propre à chaque LOOK des visuels (« = » : l'ambiance générale).
- **MASTER** : niveau général. **LASERS** et **STROBE** autorisent ou interdisent ces effets.
- **BLACKOUT (B)** éteint tout immédiatement. Les lyres gardent leur position.
- **En quittant Prism Live**, une dernière trame éteint toutes les lumières (lasers et strobes compris) : le boîtier Enttec répète sinon la dernière trame reçue.
- **STROBE DROP** suit les drops de la page DROPS (section 8) : si DETECTION AUTO ou ECLAIR + RAFALE est coupé, les lumières ne font pas de rafale toutes seules.
- Les couleurs suivent la **palette** et le **HUE** des visuels.

### 6.4 bis RÉACTION par appareil (moins fatiguer une zone)

Dans la fiche de l'appareil, à droite de TILT REPOS : **RÉACTION**.
- **SUIT TOUT** (par défaut) : comme avant.
- **SANS FLASHS** : garde les couleurs de l'ambiance (en fondu lent) et les mouvements, mais une lumière stable qui suit doucement l'énergie : ni pulsation, ni chenillard, ni strobe (même au drop et au pad STROBE).
- **AMBIANCE SEULE** : couleurs seulement. La lyre reste sur sa position de repos, sans changer de gobo ni faire tourner ses faisceaux.
Le réglage DANS LE LOOK (FIXE SUR LA CIBLE, ÉTEINT) et le flash d'un groupe tenu à la main restent prioritaires. COPIER AU GROUPE recopie aussi la réaction. Dans la liste, l'appareil affiche « SANS FLASHS - » ou « AMBIANCE SEULE - » devant son profil.
À vérifier : un PAR près du bar en SANS FLASHS reste allumé dans les couleurs, sans clignoter, pendant que les autres flashent au drop.

### 6.5 Trajectoires des lyres (ligne LYRES)

1. Choisis **GENERAL** ou un **LOOK** : un look garde la trajectoire générale (« = GENERAL ») tant que tu ne changes rien. Si tu es sur un look, la ligne suit le look actif.
2. **Trajectoire** :
   - AUTO : selon l'ambiance ;
   - CERCLE, HUIT, BALAYAGE (gauche-droite), VAGUE (haut-bas) ;
   - FIXE.
3. **Durée d'un tour** : de 1/2 mesure à 8 mesures, calée sur le tempo.
4. **TAILLE** : amplitude. **VISEE** : décale le centre du mouvement, vers le public ou vers la boule à facettes par exemple (double-clic pour revenir à 0).
5. **DECALEES** : les lyres bougent en vague au lieu de bouger ensemble.

Conseil : commence avec une petite TAILLE et vérifie que rien ne vise les yeux du public ou ne tape dans un obstacle.

### 6.5 bis Composer une scène dans un LOOK (lyre sur la boule, laser choisi)

Exemple : une lyre bloquée sur la boule à facettes, l'autre qui continue de bouger, le laser sur un motif choisi.

1. Mémorise d'abord le look dans la fenêtre principale (clic sur un look vide), par exemple la scène **LASERS** avec la figure **CROISEMENT**.
2. Page Lumières, ligne **LYRES** : choisis **LOOK 1** dans la première liste. Les lignes LASER et DANS LE LOOK règlent alors ce look-là (la ligne suit le look actif pendant le set).
3. Dans **APPAREILS**, sélectionne la lyre qui doit viser la boule :
   - **DANS LOOK 1** : **FIXE SUR LA CIBLE**, et à droite la cible **BOULE** (ou DJ, PISTE, PLAFOND) ;
   - **SUR LA CIBLE** : sa couleur (BLANC, une des 3 couleurs de la palette, ou ROUGE, ORANGE, JAUNE, VERT, CYAN, BLEU, VIOLET) et son NIVEAU ;
   - **CIBLE** : allume **VISER** (la lyre va sur la cible choisie, en blanc fixe), règle **PAN** et **TILT** jusqu'à ce que le faisceau tombe dessus, puis éteins VISER. Chaque lyre a sa propre position pour chacune des 4 cibles, qui sert dans tous les looks ;
   - **TOUR DES CIBLES** (au lieu de FIXE) : la lyre passe d'une cible réglée à l'autre, une par mesure.
4. Les autres appareils : **SUIT LE LOOK** (ambiance et trajectoire habituelles) ou **ÉTEINT** (ils restent noirs dans ce look, par exemple les PAR pour ne garder que la boule).
5. **GROUPE** : range les appareils en GAUCHE, DROITE, CENTRE ou FOND. **COPIER AU GROUPE** recopie le réglage DANS LE LOOK (de tous les looks) et la SÉCURITÉ de l'appareil choisi aux autres appareils de son groupe.
6. Ligne **LASER** (pour ce look) : **MOTIF n** (toujours ce motif, même en ambiance CALME), **AUTO** (change toutes les 4 mesures et au drop, éteint en CALME) ou **ÉTEINT** ; **COULEUR n** (la n-ième couleur du canal LASER COULEUR de ton laser) ou **COULEUR AUTO** (la palette) ; **FIGÉ** : au centre, sans rotation ni balancement ; **PILOTE** : **PILOTÉ PAR PRISM**, ou les programmes intégrés du laser **AUTO DU LASER** / **SON DU LASER** (il fait ses propres animations, Prism l'allume et l'éteint seulement). **= GÉNÉRAL** remet le réglage général.
7. Lance le look : la lyre file sur la boule (en fondu si la TRANSITION du look est un fondu) et y reste, même au drop et au strobe (seul BLACKOUT l'éteint) ; le laser prend son motif ou son programme.

### 6.5 ter Sécurité public

Ligne **SÉCURITÉ** de chaque appareil : **MIN** et **MAX** bornent le tilt d'une lyre, ou la position haut / bas d'un laser (SÉCURITÉ Y). Rien ne peut sortir de ces bornes : ni les trajectoires, ni les cibles, ni le test, ni VISER. Avec TESTER et VISER, cherche la valeur à partir de laquelle le faisceau arriverait à hauteur des yeux de la piste et mets la borne juste avant, avec de la marge pour un laser (la borne s'applique au centre du motif, pas à ses bords). Un laser ne doit jamais balayer le public.

Ligne LYRES sur **GÉNÉRAL** : la ligne LASER règle le laser de tous les looks qui n'ont pas le leur.

### 6.6 Machine à fumée / hazer

1. **AJOUTER** un appareil de type **FUMEE**, profil **MACHINE A FUMEE 1 CH** (débit) ou **HAZER 2 CH** (débit + ventilateur), à l'adresse réglée sur la machine. Vérifie le nombre de canaux dans sa notice : sinon crée un profil perso avec les rôles FUMEE et VENTILATEUR.
2. Ligne **FUMEE** de la page Lumières :
   - **AUTO** : une bouffée toutes les N secondes (TOUTES LES), de N secondes (S/BOUFFEE), au DEBIT choisi ; avec **AVANT LE DROP**, une grosse bouffée part pendant le break (DROP PRET) et s'arrête quand le drop tombe : le drop arrive dans la fumée ;
   - **A LA MAIN** : seulement quand tu le demandes ; **OFF** : jamais.
3. À la main : bouton **FUMEE !** (tenu), pad MIDI FUMEE (tenu), bouton FUMEE du mode SCENE (tenu) et du téléphone (5 s), touche **H** (5 s).
4. BLACKOUT coupe aussi la fumée. Le simulateur dessine un nuage quand la machine fume.

> Une machine à fumée met souvent quelques minutes à chauffer : la fumée ne sort pas tant que son voyant « prêt » n'est pas allumé.

---

### 6.7 Découvrir les canaux d'un appareil à la main (CANAUX..., grille DMX)

Pour un appareil dont le manuel est faux ou incomplet (laser KUB 1500 RGB...) :

1. Sélectionne l'appareil, puis **CANAUX...** (en bas à droite) : un curseur par canal, à partir de son adresse, avec quelques canaux de plus que son profil (« HORS PROFIL »).
2. Bouge un curseur (ou clique dessus et tape une valeur) : le canal passe en **MAIN** et l'appareil réagit tout de suite, même pendant un blackout. Note ce que fait chaque plage de valeurs.
3. **COPIER** met les valeurs tenues dans le presse-papiers ; **TOUT RELÂCHER** ou fermer la fenêtre rend tout à Prism.
4. Dans la grille **UNIVERS DMX**, un clic sur une case permet de taper directement sa valeur (Entrée) ; la case tenue est encadrée en jaune. Clic droit sur la case : la rendre à Prism (clic droit sur une case libre : tout rendre).
5. Corrige ensuite le profil (PROFILS...). Pour le canal LASER MOTIF, `/N` donne le nombre de motifs : la liste MOTIF de la ligne LASER en propose autant (jusqu'à 64).
6. **CATALOGUE** (laser à motifs combinés, comme le KUB : canal 2 = famille, canal 3 = motif) : règle les canaux FAMILLE / MOTIF, leur nombre (8 et 16 par défaut) et la durée par motif (3 s), puis clique **CATALOGUE**. Le laser passe tous les motifs un par un (128 en 6 min 24 s), le grand numéro « N° k  F f  M m » s'affiche dans la fenêtre : filme le laser et l'écran ensemble pour retrouver chaque motif. Les flèches **<** et **>** avancent à la main (et arrêtent le défilement). Les autres canaux sont tenus à 0 (mode DMX, taille et gradateur à une valeur visible).

### 6.8 Laser KUB 1500 RGB : FIGURES et CHORÉ

1. Dans la fiche de l'appareil, choisis le profil **LASER BOOMTONE KUB 1500 RGB 16 CH** (les 16 canaux mesurés : FAMILLE × MOTIF = 128 motifs, rotations 3D, dessin, points). La liste MOTIF de la ligne LASER propose alors les 128 motifs (n° 82 = le cochon).
2. Tout se règle sur **une seule ligne LASER** : la 1re liste dit ce que fait le laser (CHORÉ, une FIGURE, un MOTIF, ÉTEINT, AUTO / SON DU LASER), la 2e sa couleur (SUIT LES LUMIÈRES, un THÈME, une COULEUR FIXE), la 3e apparaît selon le choix (RIGOLOS pour CHORÉ, FIGÉ pour un motif). **CHORÉ (SELON LA MUSIQUE)** laisse Prism choisir :
   - **calme** (début de break, ambiance CALME) : nappes, rideau, vagues, spirale, poussière d'étoiles, une figure toutes les 4 mesures, une seule couleur ;
   - **groove** : éventail, carrés, gouttes, toutes les 2 mesures, 2 couleurs du thème ;
   - **montée** (break de plus de 4 mesures) : tunnel, roue de pointillés, couronne, rangée qui s'écrit, toutes les 4 temps puis 2 puis à chaque temps ;
   - **drop** (8 mesures après un drop) : étoile en vrille, hexagone, croix, grand cercle 3D, tous les 2 temps, multicolore les 2 premières mesures ;
   - **rigolos** : un cochon, un cœur, une autruche qui court... pendant 2 à 4 temps, au groove seulement. RIGOLOS : JAMAIS / RARES (≈ 1 fois sur 32 mesures) / SOUVENT (toutes les 8 mesures).
   Sans musique, CHORÉ éteint le laser. À droite de la ligne, Prism affiche la figure en cours et le moment de la musique (ex. « EN COURS : ÉTOILE EN VRILLE (MUSIQUE : DROP) »).
   **4 CHORÉS** (même liste, section CHORÉS) :
   - **ÉQUILIBRÉE** : celle d'avant (calme 4 mesures, groove 2 mesures, drop 2 temps), la taille pulse un peu sur le kick ;
   - **GROOVE (CHANGE PEU, TAPE FORT)** : une figure toutes les 8 mesures (2 au drop), mais elle grossit fort sur chaque kick, tourne d'un cran par kick, les points scintillent sur les charleys, la couleur change tous les 4 temps ;
   - **HYPNOSE (LENTE, ONDULE)** : figures douces qui restent 8 mesures, le laser se penche avec les basses, pas de rigolos ;
   - **FOLIE (UN MOTIF PAR TEMPS)** : une figure par temps au drop (par demi-temps en montée), rotation qui change de sens à chaque mesure, toutes les couleurs, glitch sur l'impact du drop, animations rapides, rigolos souvent.
   **TAILLE %** (curseur à droite de la ligne, 30 à 200 %) : tous les motifs sont maintenant égalisés (un petit cercle est agrandi, une grande nappe réduite) ; le curseur règle la taille commune.
   **Nouvelles figures** : BALAYAGE PUBLIC, PING-PONG (saute gauche / droite à chaque temps), ESSUIE-GLACE, TUNNEL QUI POMPE, MORPHING, ROSACE (tourne d'un cran par kick), et en rigolos BATTEMENT DE CŒUR, COMPTEUR 1-2-3-4 (le chiffre suit le temps), DANSEUSE EN RYTHME (une image par kick).
   Profil KUB 16 CH : CH9 TAILLE est à l'envers (0 = le plus grand, vérifié par Charles), écrit « 63-0 » ; CH14 = LASER GLITCH.
3. Ou choisis **une figure précise** dans la liste (elle reste tout le temps, même en CALME) : à régler par LOOK (LYRES = LOOK n), par exemple la NAPPE QUI DESCEND sur le look d'intro.
4. **Couleur** (2e liste) : SUIT LES LUMIÈRES, les thèmes GLACE, FEU, ACIDE, NÉON, PUR (figures et CHORÉ), ou une COULEUR FIXE (BLANC, ROUGE... pour le KUB).
5. **4-3-2-1** : pad MIDI « LASER 4-3-2-1 » (MIDI...) ou bouton 4-3-2-1 du téléphone : les chiffres 4, 3, 2, 1 sur les 4 temps suivants. Appuie une mesure avant le drop.
6. **Sécurité public** (SÉCURITÉ Y du laser, min > 0 ou max < 100 %) : Prism garde tout le motif dans la bande, pas seulement son centre. Un motif qui tourne balaie un cercle : son centre reste à un rayon de la borne, et si la bande est trop étroite le motif rétrécit. Avec une sécurité, aucune inclinaison 3D haut / bas (la FLEUR 3D n'est jamais choisie) et pas de zoom automatique du laser. À vérifier : régle Y MIN, lance CHORÉ FOLIE à TAILLE 200 % : aucun motif ne doit descendre sous la limite, même en tournant. Si ça dépasse encore un peu, dis-le-moi (le rayon est une estimation prudente, réglable).
7. À vérifier sur le vrai laser (et à me dire) : les vitesses des mouvements auto (rotation 140 lente ? 230 rapide ?), le sens de la nappe (elle doit descendre vers le public), les animations (autruche, kangourou) assez fluides à une image par demi-temps.

### 6.9 Créer ses propres FIGURES et CHORÉS laser

Sur la ligne LASER de LUMIÈRES, deux boutons : **FIGURES...** et **CHORÉS...**. Ils ouvrent la même fenêtre (onglets FIGURES / CHORÉS en haut). Tout est enregistré avec la session.

**Aperçu sur le laser** (case APERÇU SUR LE LASER en haut, cochée par défaut) : tant que la fenêtre est ouverte, le laser joue ce que tu édites, même sans musique (Prism tape un kick et des charleys à son tempo). Fermer la fenêtre rend la main au look en cours. Le BLACKOUT (touche B) éteint aussi l'aperçu.
**TESTER SUR UN DROP** : 1 mesure de montée qui accélère, puis le drop, comme en vrai. **UTILISER : <cible>** met la figure ou la choré sur le laser du look affiché dans LUMIÈRES (le général ou LOOK n).

**Onglet FIGURES**
1. NOUVELLE, puis tape un NOM. DUPLIQUER copie la figure, SUPPRIMER demande confirmation (un look qui l'utilisait repasse en CHORÉ ÉQUILIBRÉE). EXPORTER / IMPORTER : fichier .prismfig (pour garder ou partager ses figures).
2. Clique un motif dans la grille des 128 vignettes (F1 à F8 = familles) : il s'affiche aussitôt sur le laser. Les vignettes viennent de ta vidéo du catalogue.
3. Les 9 gestes : TAILLE, ROTATION, BASCULE G-D, BASCULE H-B, POSITION X, POSITION Y, DESSIN, POINTS, COULEUR. Chacun est :
   - **FIXE** : la valeur du curseur ;
   - **EN MOUVEMENT** : lent → rapide (le curseur VITESSE va de 16 temps à 1 temps), AUTRE SENS pour inverser ;
   - **SUR LA MUSIQUE** : sur le KICK, les BASSES, les CHARLEYS ou le TEMPS 1, en PETIT CRAN ou GROS COUP.
   Avec une SÉCURITÉ Y, BASCULE H-B reste à plat et POSITION Y reste dans la bande.
4. Coche la figure dans la 1re liste de la ligne LASER (section MES FIGURES), ou dans une choré.

**Onglet CHORÉS**
1. NOUVELLE (part d'une choré proche d'ÉQUILIBRÉE), NOM, DUPLIQUER, SUPPRIMER.
2. 5 colonnes = 5 moments : **CALME**, **GROOVE**, **MONTÉE**, **DROP**, **BREAK** (break = plus de kick). Dans chaque colonne : coche les figures (les tiennes en haut, puis celles de Prism), CHANGE (de 1 temps à 8 mesures ; MONTÉE peut ACCÉLÉRER), COULEUR (celle de la figure, une couleur fixe, multicolore, change à chaque temps / mesure), KICK (rien, grossit, tourne, figure suivante, scintille). Aucune figure cochée = laser éteint à ce moment.
3. ESSAYER sous une colonne joue ce moment sur le laser.
4. La choré apparaît dans la 1re liste de la ligne LASER (section MES CHORÉS), à côté de GROOVE, FOLIE...

À vérifier : la grille tient sur ton portable, l'aperçu suit bien les clics, TESTER SUR UN DROP, et qu'une figure supprimée ne casse aucun look.

### 6.10 Lyres SHEHDS Bee Eye 6×15 W RGBW

Profils intégrés : **LYRE SHEHDS BEE EYE 6X15W 15 CH** (conseillé) et **... 10 CH**.
1. Sur la lyre : menu 2 (« Aisle ») = **Ch15** ; menu 1 = adresse. Proposé : lyre 1 = **41**, lyre 2 = **61** (le laser occupe 1-16, les PAR 21 et 25).
2. Dans Prism : ajoute chaque lyre avec ce profil et la même adresse.
3. Vérifie avec CANAUX... (canal par canal) : CH1 pan, CH3 tilt, CH6 rotation des faisceaux (0-127 position, 128-190 tourne), CH7 dimmer, CH8 strobe (certains vendeurs mettent le strobe après les couleurs : dis-le-moi si CH8 change la couleur), CH9-12 rouge / vert / bleu / blanc, CH15 reset (laissé à 0). Si pan ou tilt part à l'envers, inverse-le dans le menu Motor Phase de la lyre.
4. La rotation des faisceaux suit la musique : arrêtée en CALME, lente au groove, rapide au drop (rôle ROTATION FAISCEAUX).

### 6.11 Derby lightmaXX Triple Derby HP 5×10 W RGBAW

Profil intégré : **DERBY LIGHTMAXX TRIPLE HP RGBAW 4 CH** (mode d'emploi Music Store LIG0011008-000, mode DMX 4 canaux).
1. Sur le derby : touche **MODE** jusqu'à « **A001** », puis UP / DOWN pour l'adresse, SET UP pour valider. Proposé : **81** (canaux 81 à 84 : le laser occupe 1-16, les PAR 21-28, les lyres 41-55 et 61-75). Mets-le où tu veux dans la chaîne, le laser reste en bout avec son bouchon.
2. Dans Prism : ajoute-le avec ce profil et l'adresse 81 (le nom proposé est DERBY).
3. Ce que fait Prism : CH1 couleurs (30 combinaisons sur 0-255, qui changent avec la palette et les mesures), CH2 rotation (0 = arrêt ; lente au groove ≈ 41, rapide au drop ≈ 170, arrêtée en CALME ; Prism ne dépasse pas 200), CH3 strobe au drop seulement (≈ 191, jamais avec FLASH SAFE, jamais en SANS FLASHS / AMBIANCE SEULE), CH4 dimmer qui pulse sur le kick.
4. À vérifier avec CANAUX... : quelle couleur donne chaque valeur de CH1 (le mode d'emploi ne donne pas la table des 30 combinaisons). Si la rotation au drop est trop rapide, copie le profil et baisse « ROTATION FAISCEAUX 1-200 » (par ex. 1-150).

## 7. Le contrôleur MIDI (pads)

1. Branche le contrôleur. Dans **RÉGLAGES... > SON**, bouton **AVANCÉ**, coche-le dans la liste des entrées MIDI (*Active MIDI inputs*).
2. Clique **MIDI...** dans la barre LIVE.
3. Pour chaque action, clique **APPRENDRE** puis frappe le pad (une note) ou le bouton (un CC).
   - Les actions : TAP, LOOK 1 à 16, LOOK OFF, LOOK SUIVANT, LOOK PRECEDENT, STROBE (MAINTENU), BLACKOUT, TEMPS 1, DROP (A LA MAIN), SETLIST SUIVANT, SETLIST PRECEDENT, FUMEE (MAINTENU), BANQUE A / B, LYRES SUR LA BOULE (MAINTENU), LASER COUPÉ / RELANCÉ, FLASH GAUCHE / DROITE / CENTRE / FOND (MAINTENU), LOOKS AUTO (MARCHE / ARRÊT).
   - **X** oublie l'assignation.
   - Un pad ne sert qu'à une seule action : si tu l'apprends ailleurs, il quitte l'ancienne.
   - **NOTES NON APPRISES = SCENES** (en haut de la page, éteint par défaut) : allumé, une note qui n'est apprise nulle part choisit une scène, comme dans Ableton (C à G, A = RETRO, A# = TEXT, B = FRACTAL, G# = retour au réglage). Laisse-le éteint avec un contrôleur DJ : ses boutons (play, cue, hot cues) envoient aussi des notes. Choisir un LOOK reprend toujours la main sur une scène imposée par une note.
4. **Fonctionnement** :
   - **STROBE** n'agit que tant que le pad est tenu (3 éclairs par seconde au plus avec FLASH SAFE) ;
   - **BLACKOUT** s'allume au premier appui et s'éteint au second ;
   - un **LOOK** vide est ignoré ;
   - **SUIVANT** et **PRECEDENT** tournent sur les looks mémorisés ;
   - **SETLIST SUIVANT / PRÉCÉDENT** : sans setlist, ils font comme LOOK SUIVANT / PRÉCÉDENT ;
   - **LYRES SUR LA BOULE** : tant que le pad est tenu, toutes les lyres vont sur leur cible BOULE en blanc plein, puis reviennent au look ;
   - **LASER COUPÉ / RELANCÉ** : un appui coupe le laser, le suivant le relance ;
   - **FLASH GAUCHE / DROITE...** : tant que le pad est tenu, les appareils de ce groupe passent en blanc plein (pas d'éclairs : FLASH SAFE respecté).
5. Quand tu frappes un pad, le bouton MIDI... affiche l'action reçue pendant un instant.

### 7.1 Mode Launchpad S (sans rien apprendre)

Branche le **Novation Launchpad S** (marche aussi avec le Launchpad et le Launchpad Mini de 1re et 2e génération ; pas les MK2 / Pro / X / Mini MK3, qui parlent un autre langage). Il s'allume tout seul et devient la console de Prism. Dans la page **MIDI...**, le bouton du haut à droite affiche **MODE LAUNCHPAD : LAUNCHPAD S PRET** ; un clic l'éteint (le Launchpad redevient un contrôleur ordinaire, à apprendre).

| Rangée | Pads |
|---|---|
| 1 | LOOKS 1 à 8, aux couleurs de leur palette (le look actif brille fort, vide = éteint) |
| 2 | LOOKS 9 à 16 |
| 3 | LOOK OFF, LOOK PRECEDENT, LOOK SUIVANT, LYRES SUR LA BOULE (tenu), LASER COUPÉ / RELANCÉ (rouge qui clignote = coupé), -, SETLIST PRECEDENT, SETLIST SUIVANT |
| 4 | Scènes TUNNEL, PARTICLES, KALEIDO, SCOPE, TERRAIN, LASERS, GLITCH, IMAGE |
| 5 | Scènes RETRO, TEXT, FRACTAL, BOUNCE, RUBANS, FAISCEAUX, AUTO |
| 6 | Les 7 palettes, puis TEXTE par-dessus |
| 7 | Les 6 transitions (COUPE, FONDU TEMPS, FONDU MESURE, VOLET, IRIS, FLASH), CALQUE, témoin FLASH SAFE (vert = activé, rouge = coupé ; le pad ne le change pas) |
| 8 | BLACKOUT, STROBE (tenu), FUMEE (tenue), DROP, TAP, TEMPS 1, FLASH GAUCHE (tenu), FLASH DROITE (tenu) |
| Ronds du haut | Les 4 temps de la mesure (le 1 en rouge), puis DROP PRET qui clignote pendant le break (appui = drop) |
| Ronds de droite | INTENSITY comme un fader : en haut 100 %, en bas 12 % |

Une scène, une palette ou une transition choisie pendant un look reprend la main à partir du look (comme le clavier). Le Launchpad S n'a que du rouge, du vert et leurs mélanges (ambre, jaune, orange) : les couleurs des looks sont rapprochées (bleu et cyan deviennent verts).

---

## 8. Les drops

Clique **DROPS...** dans la barre LIVE.

- **Comment Prism repère un drop** :
  - un **break**, c'est plus de kick pendant N mesures (réglage BREAK, 2 par défaut) alors que la musique continue ;
  - quand le kick revient, c'est le **drop** ;
  - il faut de la musique juste avant le retour du kick : après un silence, entre deux morceaux par exemple, rien ne se déclenche.
- **Ce qui se passe au drop** :
  - **DROP = TEMPS 1** : les mesures sont recalées pour que le drop tombe sur un « 1 » (sauf en LINK, qui donne déjà les mesures) ;
  - **LOOK DU DROP** : ce look est lancé PENDANT N mesures, puis Prism revient au look d'avant (avec LOOKS AUTO : au look qui suit), sauf si tu en as choisi un autre entre-temps. Mémorise ce look avant : un emplacement vide est ignoré ;
  - **ECLAIR + RAFALE** : éclair des visuels et une mesure de STROBE DROP sur les lumières, FLASH SAFE respecté ;
  - toujours : la transition de DROP des visuels, et tout ce qui change « au drop » (AUTO en AU DROP, image en AU DROP, forme FRACTAL, gobos et motifs laser). Un seul drop pour les visuels et les lumières : celui de cette page.
- **Contrôles** :
  - **DETECTION AUTO** coupée : seuls le bouton **DROP MAINTENANT**, le pad MIDI DROP et le bouton DROP (mode SCENE, téléphone) déclenchent, visuels et lumières compris ;
  - pendant le break, la fenêtre et le bouton de la barre affichent **DROP PRET**, puis **DROP !** au moment du drop.

---

## 9. Checklist du jour du test

**Installation et son**
- [ ] Premier lancement : l'assistant en français s'ouvre ; la carte son se choisit dans ses menus et le vu-mètre bouge ; il ne revient pas au lancement suivant (ASSISTANT... dans VERIF le rouvre).
- [ ] Prism Live se lance et affiche la page VERIFICATION. Le pare-feu est autorisé.
- [ ] SON : la carte son et le canal sont choisis, le vu-mètre bouge, KICK et HATS clignotent.

**Tempo**
- [ ] LINK : rekordbox est vu (« LINK : 1 APPLI »), le BPM suit et le 1er point s'allume sur le « 1 ».
- [ ] AUTO : avec un vinyle, le tempo est trouvé (« CALE »). /2 ou x2 si besoin, puis TEMPS 1.
- [ ] TAP : 4 frappes donnent le bon tempo.

**Vidéo**
- [ ] Le plein écran s'affiche sur le projecteur (SCREEN + F).
- [ ] SPOUT : bouton SPOUT ON, la source « Prism Live » apparaît dans OBS (plugin Spout2) ou Resolume.
- [ ] Mapping : M, les 4 coins posés sur la surface, M pour finir. Le réglage est retrouvé après avoir fermé puis rouvert l'appli.

**DMX**
- [ ] Le port COM de l'Enttec est visible et choisi, l'état affiche environ 40 TRAMES/S.
- [ ] Chaque appareil est ajouté avec la bonne adresse, aucune adresse en rouge.
- [ ] TESTER sur chaque appareil : c'est le bon qui clignote.
- [ ] PAR : les couleurs correspondent (rouge = rouge). Sinon, l'ordre des canaux du profil est faux.
- [ ] Lyres : pan et tilt dans le bon sens (MIROIR sinon), la position de repos est correcte, la roue et les gobos changent.
- [ ] Laser : il s'allume quand ça joue et s'éteint en CALME et en blackout. Sinon, ajuste la valeur LASER MODE du profil.
- [ ] Strobe : avec FLASH SAFE coupé, le canal strobe de l'appareil est utilisé. Avec FLASH SAFE activé, 3 éclairs par seconde au plus.
- [ ] BLACKOUT (B) éteint tout.
- [ ] Quitter Prism Live pendant que ça joue : toutes les lumières s'éteignent (laser compris).
- [ ] Trajectoires : CERCLE, HUIT et BALAYAGE suivent le tempo. Un look avec sa propre trajectoire la prend bien quand on l'active.
- [ ] Scène composée (6.5 bis) : VISER amène la lyre sur la boule ; dans le look, elle y reste en blanc fixe pendant que l'autre lyre bouge ; un PAR sur ÉTEINT reste noir ; le laser garde le MOTIF choisi, sa COULEUR, et reste allumé quand la musique s'arrête (CALME). Un autre look sans réglage propre retrouve le laser AUTO.
- [ ] Laser KUB 1500 RGB : avec le profil fourni, TESTER l'allume ; dans le tableau UNIVERS DMX, CH1 = 60, les positions (CH7, CH8) ne dépassent jamais 127. Chaque MOTIF et chaque COULEUR choisis donnent bien un motif / une couleur différents sur le laser (sinon, ajuste /N dans une copie du profil).
- [ ] Sécurité : MIN réglé sur une lyre en trajectoire VAGUE ample : elle ne descend plus sous la borne, même en VISER sur une cible plus basse ; même chose pour le laser (SÉCURITÉ Y).
- [ ] Programmes du KUB : PILOTE = AUTO DU LASER puis SON DU LASER dans un look : il fait ses propres animations ; retour à PILOTÉ PAR PRISM : il reprend le motif choisi.
- [ ] Fondus : deux looks avec la lyre sur des cibles différentes, TRANSITION FONDU MESURE : elle glisse de l'une à l'autre en une mesure ; COUPE : elle saute.
- [ ] Cibles : BOULE, DJ et PISTE réglées avec VISER ; un look en TOUR DES CIBLES passe de l'une à l'autre à chaque mesure ; couleur VIOLET à 40 % sur la boule.
- [ ] Groupes : PAR de gauche en GAUCHE, de droite en DROITE, ambiance GAUCHE-DROITE : ça alterne à chaque temps. COPIER AU GROUPE recopie bien le réglage.
- [ ] À la main : pads LYRES SUR LA BOULE (tenu), LASER coupé / relancé, FLASH GAUCHE (tenu), au Launchpad (rangées 3 et 8) et au téléphone (BOULE, LASER, FLASH G / D).
- [ ] Import : un fichier .qxf téléchargé sur open-fixture-library.org (un de tes appareils) : les profils apparaissent, l'appareil réagit comme prévu (TESTER).
- [ ] Scène LASERS à l'écran : figure CROISEMENT mémorisée dans un look, elle reste pendant plusieurs phrases ; retour en AUTO : elle change toutes les 4 mesures.

**Setlist et mode SCENE**
- [ ] Setlist de 3 ou 4 étapes, N (et le pad SETLIST SUIVANT) les enchaîne dans l'ordre.
- [ ] Mode SCENE (F2) : lisible de loin, les boutons LOOK, BLACKOUT et STROBE répondent ; Espace, Entrée, B, N marchent, et F2 ressort du mode SCENE.
- [ ] Téléphone : la page s'ouvre, LOOK, SUIVANT, BLACKOUT et STROBE tenu agissent dans la seconde. Strobe tenu puis wifi du téléphone coupé : le strobe s'arrête en une seconde.

**Nouveautés (16 looks, transitions, fumée, Launchpad, téléphone)**
- [ ] 16 looks : mémoriser un look en banque B (rangée du bas, clic), le rappeler depuis la banque A, depuis le mode SCENE et depuis le téléphone.
- [ ] Aperçu : il montre le look suivant de la setlist ; en survolant un look de la rangée, il montre celui-là.
- [ ] TRANSITION : FONDU TEMPS et FONDU MESURE fondent en rythme, IRIS et VOLET s'ouvrent, COUPE coupe net ; au drop, toujours une coupe nette.
- [ ] RUBANS et FAISCEAUX en plein écran 1080p : fluides. FAISCEAUX avec les lyres branchées : chaque faisceau suit sa lyre.
- [ ] Fumée : FUMEE ! tenu fait fumer la machine ; AUTO lance une bouffée toutes les N secondes ; pendant un break (DROP PRET), la bouffée part et s'arrête au drop ; BLACKOUT coupe.
- [ ] Launchpad S : les LOOKS s'allument à leurs couleurs, chaque rangée répond, STROBE et FUMEE n'agissent que tenus, les ronds de droite règlent INTENSITY, les ronds du haut battent la mesure. MODE LAUNCHPAD éteint : il redevient un contrôleur à apprendre.
- [ ] Téléphone : MESSAGE « TEST » 10 S s'affiche sur le projecteur puis disparaît ; FIXE reste jusqu'à X.

**MIDI et drops**
- [ ] Pads appris : LOOK 1 et 2, STROBE tenu, BLACKOUT, TAP, DROP. Les autres boutons du contrôleur ne changent pas la scène (NOTES NON APPRISES = SCENES éteint).
- [ ] MOSAIC : avec ton logo ou une photo, GRILLE TEMPS passe de 2×2 à 4×4 puis 8×8 sur les kicks, revient à 2×2 au drop ; SCROLL, SPIN, VAGUE et MIRROR bougent bien en rythme ; un look rappelle la mosaïque telle quelle.
- [ ] BANDS : à 100 %, l'image respire sur les basses et scintille sur les charleys ; à 0 %, plus rien.
- [ ] CAMERA : webcam du portable puis carte d'acquisition HDMI : l'image arrive (CAM 30 IMG/S), le menu change de caméra, CUT BEAT fige l'image au rythme, calque SCREEN sur LASERS. CAMERA éteint : le voyant de la webcam s'éteint.
- [ ] CLIPS : un dossier avec 2 ou 3 clips MP4 (dont une vidéo de téléphone filmée en hauteur : elle doit s'afficher droite). Le clip se lit, pompe sur les kicks en TEMPO, ralentit au break ; CUT BEAT saute dans le clip à chaque temps ; au drop il repart du début en négatif. Calque SCREEN sur LASERS, MASK sur FRACTAL. En plein écran 1080p, ça reste fluide.
- [ ] Drops : avec un morceau qui a un vrai break, DROP PRET s'affiche puis DROP ! au retour du kick, avec le zoom et l'onde de choc. Le look du drop tient N mesures puis on revient au look d'avant.
- [ ] DETECTION AUTO coupée : une transition de DJ avec un trou de kick ne déclenche plus ni zoom de drop ni rafale de lumières.

---

### Fichier de show (sauvegarde avant une soirée, ou pour un autre ordinateur)

**RÉGLAGES... > AFFICHAGE, INFOS > FICHIER DE SHOW** :
- **SAUVEGARDER LE SHOW...** écrit un seul fichier `.prismshow` (dans Documents > RAVIE Prism Live > Shows par défaut) avec les looks, LOOKS AUTO, la setlist, les pads MIDI, les drops, le tempo, le mapping, et toute la page Lumières (appareils, profils, ambiances, figures et chorés laser). Pas la carte son ni la taille des fenêtres, qui dépendent de l'ordinateur.
- **CHARGER UN SHOW...** demande confirmation, garde d'abord une copie de ce que tu as (« Avant chargement 2026-12-24 18h00.prismshow ») puis remplace tout. Le boîtier DMX choisi sur cet ordinateur est gardé (COM3 sur un PC, un autre nom sur Mac).
- Pour le Mac : copie le fichier (clé USB, mail), puis CHARGER UN SHOW. Les dossiers d'images et de clips sont des chemins du PC : rechoisis-les sur le Mac. Le mapping du projecteur aussi est à refaire (touche M) si le projecteur n'est pas le même.

- [ ] SAUVEGARDER LE SHOW, retirer un appareil dans Lumières, CHARGER LE SHOW : l'appareil revient, et le fichier « Avant chargement... » existe.

### Pendant le set : verrou, fermeture, plantage

- **VERROU** (2e ligne de la barre LIVE, ou **Ctrl+L** ; Mac : **Cmd+L**) : seules **Espace** (TAP), **Entrée** (TEMPS 1) et **B** (BLACKOUT) agissent encore. Une touche effleurée ne change plus la scène, et Échap / F ne ferment plus le plein écran du projecteur. La souris, les pads MIDI et le téléphone marchent toujours. Le verrou est gardé d'un lancement à l'autre.
- **Quitter** (croix, Alt+F4, Cmd+Q) demande confirmation : « Quitter PRISM LIVE ? ». Entrée = QUITTER.
- Après un **plantage** (ou une coupure de courant, ou l'appli forcée à quitter), le lancement suivant le dit, rappelle que les réglages sont sauvegardés toutes les 20 s, et propose **VOIR LE RAPPORT** s'il y en a un.

### Ce qui se passe si un câble saute (à vérifier une fois)

- [ ] **Câble du projecteur débranché** pendant le plein écran : l'image se retire (« PROJECTEUR DÉBRANCHÉ : PLEIN ÉCRAN EN ATTENTE ») au lieu de couvrir rekordbox sur le portable. **Rebranché** : elle repart toute seule sur le projecteur.
- [ ] **Carte son débranchée** : l'image et les lumières gardent le rythme (au dernier tempo, ou celui de Link). Rebranchée : Prism la reprend (aussitôt en Windows Audio ; en ASIO, la recherche s'espace jusqu'à toutes les 20 s).
- [ ] **Boîtier DMX rebranché sur une autre prise USB** (son numéro de COM change) : s'il n'y a qu'un boîtier de ce genre, Prism le retrouve ; la page Lumières et VÉRIF affichent « BOÎTIER RETROUVÉ, CHOISI SUR COM3 ». Pense à le rechoisir dans la page Lumières pour la prochaine fois.

### Sur un portable : VUE LIVE

- Le bouton **VUE LIVE** (1re ligne de la barre) cache les lignes de préparation (IMAGES / CLIPS, EFFETS, TEXTE, RACCOURCIS) : le reste est plus grand et lisible. Recliquer pour tout revoir. Sur un écran de moins de 900 points de haut (1366 x 768, 1440 x 900), Prism Live s'ouvre en VUE LIVE et en fenêtre agrandie la première fois.
- La fenêtre garde sa taille, sa place et la vue choisie d'un lancement à l'autre.

## 10. Dépannage

| Problème | Que faire |
|---|---|
| Une touche ne fait rien, « CLAVIER VERROUILLÉ » | Le VERROU est mis : Ctrl+L (Mac : Cmd+L) ou le bouton VERROUILLÉ pour le libérer. |
| « Windows a protégé votre ordinateur » | Normal pour une appli non signée : *Informations complémentaires* > *Exécuter quand même* (voir section 1). Mac : section « Sur Mac ». |
| Rien ne bouge avec la musique | RÉGLAGES... > SON : bonne carte, bon canal coché ? Le vu-mètre bouge-t-il ? Monte **SENS** ou clique **CALIBRER (10 S)**. Sans aucun son (PAS DE SIGNAL depuis 4 s), les visuels respirent seuls sur le tempo, doucement et sans éclair : ce n'est pas la musique qui les fait bouger. Les lumières, elles, restent calmes. |
| La fenêtre LUMIÈRES est plus grande que l'écran | Elle défile : barre à droite, ou molette de la souris sur une zone sans réglage. |
| LINK : « PERSONNE » | Link est-il activé dans rekordbox (mode Performance) ? Les deux ordinateurs sont-ils sur le même réseau ? Le pare-feu autorise-t-il Prism Live (Paramètres Windows > Pare-feu > Autoriser une application) ? |
| Tempo AUTO double ou moitié | Boutons **/2** ou **x2**. |
| Le « 1 » est décalé | **TEMPS 1** (Entrée) sur le premier temps. Avec les drops, active DROP = TEMPS 1. |
| Le port COM n'apparaît pas | Pilote FTDI VCP, option *Charger VCP*, puis débrancher et rebrancher. Bouton **R**. Essaie un autre port USB. |
| TRAMES/S mais aucun appareil ne réagit | Appareil en mode DMX ? Bonne adresse ? Câble ou adaptateur 5 vers 3 broches ? Bouchon DMX en bout de chaîne ? Regarde le tableau UNIVERS DMX : les valeurs bougent-elles aux bonnes adresses ? |
| Couleurs fausses ou appareil qui fait n'importe quoi | Le nombre de canaux réglé sur l'appareil ne correspond pas au profil. Choisis le bon profil, ou crée-le dans PROFILS... d'après le manuel. |
| Lyre qui part dans le mauvais sens | **MIROIR**, ou ajuste PAN REPOS et TILT REPOS. |
| Laser éteint | Mode DMX activé sur le laser ? LASERS autorisé ? Ambiance différente de CALME (ou un MOTIF choisi) ? Le look n'a pas le laser sur ÉTEINT ? Vérifie la valeur LASER MODE du profil. |
| Pas de strobe | **STROBE** autorisé dans la page Lumières ? FLASH SAFE limite à 3 éclairs par seconde sans utiliser le canal strobe : c'est voulu. |
| Un pad MIDI ne fait rien | Contrôleur coché dans RÉGLAGES... > SON > AVANCÉ ? Assignation visible dans MIDI... ? Réapprends le pad. |
| Les drops ne se déclenchent pas | DETECTION AUTO activée ? Le break dure-t-il au moins la valeur de BREAK ? Il faut que la musique continue pendant le break. |
| La page du téléphone ne s'ouvre pas | Même wifi ? Télécommande activée ? L'adresse commence-t-elle par 192.168 (sinon **ADRESSE SUIVANTE**) ? Pare-feu Windows : autoriser Prism Live sur les réseaux **privés**, et le wifi de la maison doit être déclaré « réseau privé » (Paramètres > Réseau > Wi-Fi > propriétés). Wifi public ou de club : utilise le partage de connexion du téléphone. |
| L'interface clignote ou devient noire au survol | Corrigé (rendu logiciel des fenêtres de Prism Live). Si ça revient : mets à jour le pilote de la carte graphique et envoie une vidéo de l'écran. |
| Le plein écran saccade (moins de 60 I/S) | Regarde le compteur I/S. Portable : branche le chargeur et mets le mode d'alimentation sur « Performances ». Carte graphique double (Intel + NVIDIA/AMD) : Paramètres > Système > Écran > Graphiques, choisis « Hautes performances » pour RAVIE Prism Live. |
| Une ligne de couleur au bord du plein écran | Corrigé (bord du plein écran mal arrondi avec la mise à l'échelle Windows 125 % / 150 %). Si elle revient : note la mise à l'échelle et la résolution du projecteur. |
| Le plein écran n'est pas sur le projecteur | Windows + P > Étendre, puis choisis l'écran dans SCREEN. |
| CAMERA : « PAS DE SIGNAL » ou « CAMERA OCCUPEE » | Ferme les autres applis qui utilisent la caméra (Teams, OBS, Zoom...). Carte d'acquisition : vérifie que la source envoie bien une image (résolution 1080p ou 720p). Mac : autorisation dans Réglages Système > Confidentialité > Caméra. |
| Un clip n'apparaît pas dans les vignettes | Format lu par Windows ? (MP4 H.264 conseillé ; HEVC : extension du Microsoft Store). Attends la fin de LECTURE x/y à côté du nom du dossier. |
| Image noire ou plantage au démarrage | Mets à jour le pilote de la carte graphique (il faut OpenGL 3.2). Un rapport est écrit dans `%TEMP%\RAVIE Prism Live crash.txt` (Mac : sur le Bureau) : envoie-le. |

Pour tout retour après le test (valeurs de profils à corriger, comportements à ajuster), note le modèle exact des appareils et ce que montre le tableau UNIVERS DMX : c'est ce qui permet d'ajuster rapidement.
