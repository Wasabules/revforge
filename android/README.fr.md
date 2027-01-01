# Les voix de Revforge sur un téléphone

*[English version](README.md)*

Une petite application Android qui fait sonner plusieurs voitures à la fois, chacune calculée par son propre fil, et qui mesure ce que cela
coûte. Dans un navigateur, toutes les voix passent par un seul fil audio ; un programme natif peut en donner un à chaque voiture. L'application
dit, sur votre appareil, ce que coûte une voix, combien de voitures tiennent, et ce qu'apportent les fils et les niveaux de détail.

Aucune permission, aucun accès au réseau, aucun son enregistré : tout est simulé sur place, et le résultat du banc ne part que si vous le
partagez.

| Dossier | |
| --- | --- |
| `engine/` | le moteur audio, en C++ portable : une voix par voiture, son avance dans un tampon circulaire sans verrou, le mélange et son limiteur, le banc |
| `cli/` | le même moteur et le même banc en ligne de commande, sans téléphone ni carte son |
| `app/` | l'application : Java sans dépendance, AAudio |
| `tests/` | les essais du moteur |

## Construire

Il faut le SDK Android (`ANDROID_HOME`, `~/Android/Sdk` par défaut) avec le NDK 27.1.12297006, les build-tools 36.0.0 et la plateforme
android-36, Java 17 ou plus, CMake, Ninja et Python 3. Ni Gradle, ni téléchargement.

```bash
android/build.sh          # android/build/revforge-voices.apk ; ABIS="arm64-v8a" pour une seule architecture
```

L'APK est signé avec la clé de débogage d'Android : de quoi l'installer soi-même, pas le publier.

## Installer

Copiez l'APK sur le téléphone et ouvrez-le (Android demande d'autoriser l'installation depuis cette source), ou, téléphone branché :
`adb install -r android/build/revforge-voices.apk`. Android 8.0 ou plus.

## S'en servir

Choisissez une voiture, *Démarrer*, puis faites glisser le pouce sur l'accélérateur : sa hauteur fait l'enfoncement. Les autres voitures se
conduisent seules autour de vous. Le son s'arrête quand vous quittez l'application.

Les mesures, en direct :

- **Part d'un cœur** : le temps de processeur que prend une voix, sur la durée du son qu'elle rend. À 100 %, un cœur ne fait que cela. Un
  appareil peu chargé ralentit ses cœurs, et la part monte d'autant : le banc, lui, mesure à pleine vitesse.
- **Pire bloc** : le plus long calcul d'un bloc de 128 échantillons (2,7 ms de son) dans la dernière seconde, et le cœur qui l'a fait.
- **Blocs manqués** : les fois où la sortie a demandé du son à une voix qui n'en avait plus d'avance. **Trous à la sortie** : ceux que le
  système a comptés, surtout quand un seul fil fait tout. Les deux s'entendent.
- **Tampon** et **avance des fils** : le retard de la sortie, et ce que chaque fil calcule d'avance. Les deux partent au plus court et
  s'allongent à chaque manque ; leur somme est le retard entre la pédale et le son.

Le banc (*Mesurer cet appareil*, moins d'une minute, muet) donne le coût d'une voix pour quatre voitures, à chaque niveau de détail, sur un cœur
rapide, puis le nombre de voitures qui tiennent en temps réel sans un manque, de 1 à 16 : par un seul fil, puis un par voiture. « Sur 4 roues »
est la voix d'un jeu, avec la brique véhicule et les sons de ses pneus. Un téléphone chaud, ou en économie d'énergie, tient moins de voitures.

## Essayer sans téléphone

```bash
cmake -S android -B android/build/host -G Ninja && cmake --build android/build/host
android/build/host/revforge-voices bench --lang fr
android/build/host/revforge-voices play --car v8_cross_plane --cars 4 --threads off --wav essai.wav
android/build/host/revforge-voices-tests
```

`-DREVFORGE_SANITIZE=thread` ou `address,undefined` construit le tout sous l'analyseur. Un rappel audio simulé (blocs de 4 ms, deux d'avance)
remplace la carte son ; sur un ordinateur occupé par autre chose, le nombre de voitures par un seul fil varie beaucoup d'un essai à l'autre.
