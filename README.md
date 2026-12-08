# Tessel

Instrument arp et glitch en VST3 et en application autonome. Les deux formats partagent la même interface et le même moteur C++/JUCE.

## Jouer

- **Play** lance une phrase de démonstration. Dans le piano roll de FL Studio ou depuis un clavier MIDI, joue un accord pour alimenter l’arpégiateur. Coupe **ARP** pour jouer directement en polyphonie.
- Les cases activent les pas du motif. Choisis une longueur de 3 à 16 pas ou **Host bar** pour suivre la mesure du DAW dans la limite de 16 pas. **Rate**, **Direction**, **Span**, **Swing** et **Gate** règlent le phrasé. **Host sync** suit le tempo et la position du DAW pendant sa lecture. **Tempo** règle l’horloge interne. Le bouton **Play** utilise l’horloge interne.
- **DUNE** superpose deux oscillateurs analogiques virtuels, **WIRE** utilise la modulation de fréquence, **REED** produit un pincement à harmoniques amorties, **CUT** joue les tranches du sample. **HALO** utilise la synthèse additive, **PRISM** mêle modulation en anneau et en phase, et **MIST** ajoute un souffle modulé à une voix tonale.
- Glisse un WAV, AIFF, FLAC ou OGG sur l’instrument, ou charge **Demo loop**. Trois sensibilités de détection par transitoires et une grille de 16 tranches sont disponibles. Clique une tranche pour l’écouter. En mode CUT, les notes MIDI à partir de la note 60 parcourent les tranches, avec répétition sur la plage du clavier. **Tune** change la vitesse de lecture.
- Le VST3 enregistre les paramètres, le motif et les octets du sample dans l’état du projet. En autonome, le menu **Options** permet de sauvegarder et charger l’état. Les imports sont analysés en arrière-plan. Les limites sont de 192 Mio par fichier et de 16 777 216 trames décodées, soit environ 6 min 20 s à 44,1 kHz.

## Jeu, tonalité et rythmes

- **Classic** joue l’arpège de base. Dans CUT, les notes sélectionnent les tranches à leur vitesse d’origine. **Tune** accorde chaque déclenchement à la note jouée, relativement à **Sample Root**. Avec l’arpège actif, les tranches avancent au fil du motif.
- **Chroma** parcourt les demi-tons à partir de la note tenue la plus basse. Dans CUT, ces notes transposent les tranches. Avec **Perfect Note**, les notes générées sont ramenées à la gamme choisie.
- **Chords** transforme les notes en triades, accords de septième, sus4 ou quintes. Choisis le renversement avec **Invert**. Désactive **ARP** pour jouer les accords directement, ou active-le pour les déclencher sur les pas.
- **Perfect Note** applique une tonique et une gamme, y compris aux accords et au jeu direct. **Tune** et **Fine** dans le panneau Voice règlent la transposition globale en demi-tons et en cents.
- **Rate** propose des divisions droites, pointées, en triolets, cinq ou sept impulsions par temps. **Direction** comprend l’ordre de jeu, les parcours de l’extérieur vers l’intérieur et l’inverse, ainsi qu’une marche aléatoire.
- **Filter Shape** sélectionne passe-bas, passe-haut, passe-bande, coupe-bande ou bypass. **Cutoff** et **Resonance** règlent le filtre des synthés et du sampler.
- Tourne **Glitch** au-delà de 100 % pour ajouter **Burn**, jusqu’à 150 %. Les pixels s’animent et une distorsion à repliement est mélangée au signal. Burn possède son propre paramètre d’automation, ce qui préserve les automations Glitch existantes.

## Jouer en direct

- En autonome, **Fullscreen** ou **F11** bascule le plein écran. **Échap** revient à la fenêtre. La mise en page garde ses proportions et se centre sur les écrans larges.

- Dans la version autonome, ouvre **Audio / MIDI**, choisis ta sortie et coche ton contrôleur dans la liste des entrées MIDI. Le voyant **MIDI** réagit aux notes reçues. Dans un DAW, le routage MIDI se règle dans l’hôte.
- **Keys** transforme le clavier d’ordinateur en piano tant que Tessel a le focus. Choisis **QWERTY** ou **AZERTY**, change d’octave avec **– / +**, et tiens **Maj** pour jouer avec une vélocité forte. Les notes suivies par le clavier d’ordinateur sont relâchées si Tessel perd le focus.
- La pédale de sustain (CC 64), la molette de modulation (CC 1) et le pitch bend (±2 demi-tons) sont pris en charge. **Latch** maintient l’accord de l’arpégiateur jusqu’à l’accord suivant. **Panic** coupe aussi les retards et l’audition. En autonome, **F12** déclenche Panic.
- Pour affecter une commande physique, clique droit sur l’une des huit grandes molettes, sélectionne **Learn MIDI CC**, puis bouge la commande. L’affectation conserve le canal MIDI. Le clic droit permet aussi de supprimer l’affectation.
- **Presets** propose des sons de départ et permet d’ouvrir ou d’enregistrer un fichier `.tessel`. Le fichier contient le motif, les paramètres, les affectations MIDI et le sample. **Tap** règle le tempo interne à partir de tes clics.

## Les huit molettes

| Molette | Action |
| --- | --- |
| Body | Ajoute une sous-octave aux synthés et augmente la densité de saturation. |
| Mind | Fait dévier l’arpège de son ordre et enrichit la modulation de WIRE. |
| Soul | Élargit la stéréo, prolonge la relâche et ajoute un vibrato aux synthés. |
| Karma | Fait varier les accents, laisse des silences et inverse parfois des tranches. |
| Color | Ouvre le filtre, augmente la saturation et enrichit la FM. |
| Glitch | Dégrade la résolution et la fréquence apparente, hache les pas et peut inverser les tranches. |
| Ether | Dose le délai stéréo croisé calé au tempo et sa réinjection. |
| Blur | Adoucit les attaques et le haut du spectre, puis mélange des échos courts diffus. |

Les commandes classiques Attack, Decay, Sustain, Release, Cutoff, Resonance, Tune, Fine et Level sont dans **Voice**.

## Installation des binaires

- **Linux x86-64**. Extraire l’archive et lancer `./Standalone/Tessel` depuis son dossier. Pour un hôte VST3 Linux, copier le dossier entier `VST3/Tessel.vst3` sous `~/.vst3/`.
- **Windows x64**. L’application générée est `Tessel.exe`. Copier le bundle VST3 entier dans `C:\Program Files\Common Files\VST3`.
- **macOS**. L’application générée est `Tessel.app`. Copier le bundle VST3 dans `~/Library/Audio/Plug-Ins/VST3/` ou `/Library/Audio/Plug-Ins/VST3/`. La compilation locale ou la CI produit des binaires de développement. Une distribution macOS nécessite son propre processus de signature et de notarisation.

Dans FL Studio sur Windows ou macOS, ouvrir **Options → Manage plugins**, lancer **Find installed plugins**, puis charger Tessel comme instrument. Le VST3 Linux est destiné aux hôtes Linux compatibles.

## Compilation

Prérequis communs. CMake 3.22 minimum, connexion pour récupérer JUCE 8.0.12, compilateur C++20. Sous Linux, les dépendances APT sont listées dans le workflow. Sous macOS, installer les outils Xcode. Sous Windows, utiliser Visual Studio 2022 avec les outils de bureau C++.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

Sous Windows, ajouter `-A x64` à la commande de configuration avec le générateur Visual Studio. Sur macOS, ajouter `"-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"` pour une compilation universelle. Les binaires sont dans `build/Tessel_artefacts/Release/`. Le workflow GitHub Actions fourni compile, teste et archive les deux formats sur les trois systèmes.

JUCE est disponible sous double licence AGPLv3 ou commerciale. Consulter les conditions du framework avant redistribution. [Licence de JUCE 8.0.12](https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md)

## License

Tessel is licensed under GNU AGPL version 3. See [LICENSE](LICENSE). The release includes the JUCE license notice and this repository provides the corresponding Tessel source for the Linux build.

## Mises à jour et samples inclus

- **Config → Updates** vérifie les releases stables à l’ouverture, puis environ une fois par heure quand l’éditeur reste ouvert. Le menu permet aussi de vérifier immédiatement ou d’ouvrir les notes de version GitHub.
- Sous Linux x86-64, **Automatic updates** est activé pour les installations utilisateur dans `~/.vst3/Tessel.vst3` et `~/.local/bin/tessel`. L’option peut être décochée dans le menu. Le format ouvert télécharge, vérifie et installe sa mise à jour en arrière-plan. Tessel garde une copie dans le dossier caché `.tessel-backups` à côté de l’installation.
- En autonome, **Restart Tessel** sauvegarde la session et relance l’application. Avec l’installation automatique désactivée, **Install and relaunch Tessel** fait les deux en un clic. Le VST3 installé prend effet au prochain lancement du DAW.
- Sur Windows, macOS et pour les installations portables, **Download verified package** vérifie le SHA-256 publié par GitHub et récupère le ZIP correspondant. Ferme l’hôte avant de remplacer les binaires. Une release ancienne ou sans ZIP vérifiable reste accessible depuis la page GitHub.
- **Samples → Bundled Samples** contient **Pocket Relay** et **tesselate-me.wav** en autonome et en VST3. Choisis un sample et clique sur **Play** pour essayer le séquenceur. Le WAV de *tesselate-me* est aussi proposé séparément avec chaque release.
- La CI prépare les ZIP sur chaque plateforme. Pour une release, créer le tag `vX.Y.Z` sur un commit dont la version CMake correspond. Le workflow prépare un brouillon GitHub avec les trois ZIP de plateforme, le pack de samples et les sommes SHA-256. La notification devient active une fois ce brouillon publié comme release stable.

## Tranches manuelles et motifs par pas

- Charge un sample dans **Samples** ou **Import audio**, puis clique sur **Edit** pour copier la grille actuelle dans une carte manuelle. Double-clique dans une zone libre de la forme d’onde pour ajouter une coupe, glisse sa poignée pour la déplacer et clique droit sur la poignée pour la supprimer. Un clic ailleurs permet d’écouter la tranche. **Snap** cale les marqueurs sur un passage par zéro proche.
- La molette zoome autour du curseur, et **Maj + molette** déplace la vue. Les boutons **−**, **+** et **Fit** changent le zoom. Quitter **Edit** remet la carte automatique et conserve les coupes manuelles.
- **Slice Fade** règle le fondu jusqu’à 100 ms. Quand l’arpégiateur enchaîne deux voix de sample qui se chevauchent, la tranche sortante et la suivante sont fondues l’une dans l’autre. **Slice Blur** adoucit les bords par mélange avec des lectures légèrement décalées, indépendamment de la macro **Blur**.
- Clique droit sur un pas pour régler la tranche, le décalage de hauteur en demi-tons, le sens de lecture, la probabilité et le nombre de déclenchements (1–8). **Auto** conserve le choix de tranche de l’arpégiateur, et **Follow** conserve ses variations de sens. La probabilité est évaluée une fois par pas et les répétitions partagent sa durée.
- Les coupes, les transitions et les réglages par pas sont enregistrés dans les presets `.tessel` et dans l’état du VST3.

## Interface de performance

- **Config** regroupe les mises à jour, les périphériques en autonome, le clavier d’ordinateur et le site de Zachari.
- **Your Presets** contient les huit presets inclus et les sons que tu enregistres dans la banque utilisateur. Les fichiers restent disponibles après fermeture.
- Les huit macros montent à 200 % sur deux tours. Le pictogramme de chaque macro ouvre trois réglages d’appoint. **Velocity** règle la réponse à la vélocité et **Level** le niveau de sortie.
- En mode ARP, un clic droit sur une touche la maintient jusqu’au clic droit suivant ou à **Panic**. Le clavier indique les notes maintenues et celles qui sonnent.

## Envoyer une prise vers FL Studio ou Ableton Live

1. Clique sur **Capture** pour démarrer à la première note, puis sur **Finish** pour terminer. Le bouton **Cycles** propose de 1 à 16 cycles et enregistre à partir du pas 1, même si ce pas est muet. Lance **Play**, ou joue des notes en mode ARP. La durée maximale d’une prise est de 60 secondes. Tessel signale une prise partielle si elle atteint cette limite.
2. Glisse **Drag MIDI** dans le Piano Roll de FL Studio ou vers une piste MIDI de Live. Le fichier contient les hauteurs, vélocités et durées jouées, y compris les répétitions et les variations de probabilité de la prise.
3. Glisse **Drag WAV** dans la Playlist de FL Studio ou vers une piste audio de Live. Le WAV 24 bits contient la sortie de Tessel, avec les slices, le filtre et les effets. Pour garder la queue des effets, utilise **Capture** et clique sur **Finish** après l’avoir laissée sonner.

Un clic sur **Drag MIDI** ou **Drag WAV** permet aussi d’enregistrer le fichier pour l’importer depuis le DAW. Tessel conserve les prises dans **Tessel/Captures** dans le dossier de données utilisateur, pour que les projets qui référencent directement le WAV puissent le retrouver.

**Voice settings** règle la limite de voix et propose le glide et le legato pour les synthés en mono. Le clic droit sur le tempo choisit la synchro DAW et celui sur **Filter Shape** ouvre le cutoff et la résonance.

**Glitch** propose un mode granulaire avec répétitions et un mode **Legacy bitcrush**. Les sauvegardes existantes qui précèdent ce réglage gardent le mode historique. Le mode **Smear** de **Blur** étale les transitoires en prolongeant leur énergie par bandes de fréquences, avec traitement stéréo.

Dans **Config**, **Choose turtle image…** permet de choisir un PNG local pour l’emblème. Il est affiché sur une grille de 24 × 24 et une palette RVB de 64 couleurs au maximum. Sur macOS, Tessel peut utiliser la tortue emoji fournie par le système. Les autres systèmes utilisent par défaut la tortue transparente de [Google Noto Emoji](https://github.com/googlefonts/noto-emoji/tree/v2.051), sous [licence Apache 2.0](assets/LICENSE-Noto-Artwork.txt).
