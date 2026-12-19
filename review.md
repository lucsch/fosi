# Revue du code FOSI

Revue de `src/` réalisée en décembre 2026. Les numéros de ligne correspondent au commit `cd60221`.
Les points marqués « probable » n'ont pas été vérifiés dans l'application.

## Déjà corrigé (commit `cd60221`)

- [x] **Export Excel** : les valeurs égales à 0 n'étaient pas écrites (`Excel.cpp`, `Write(double)`).
- [x] **SLBL, bouton « Browse »** : `GetStringSelection()` renvoyait une chaîne vide pour un chemin saisi. Le code utilise maintenant `GetValue()` (`createslbl_dlg.cpp`).
- [x] **Direction et pendage NaN** pour un plan horizontal ou 3 points alignés (`PlIntOperation::GetPlaneInfo`).
- [x] **Infobulles Draw et Modify** : elles affichaient « Start edition » (`framemain.cpp`).
- [x] **`plint_dlg.cpp:235`** : la vérification portait sur `myRenderer` au lieu de `myRendererVect`, ce qui provoquait un crash si la couche de lignes était introuvable.
- [x] **Fuites de l'intersection de plans** : le tampon `imgdata` n'était pas libéré après un `break`, et les géométries de `_ConvertPolygonToLines` n'étaient jamais libérées.
- [x] **Tests unitaires** : passage de CxxTest à GoogleTest (`test/`), avec exécution en CI.

## Corrigé ensuite (non commité)

- [x] **Bug 2, SLBL et NoData** : les pixels NoData (NaN compris) et leurs voisins restent fixes, ils sont exclus du volume, et le raster résultat reçoit la même valeur NoData que le MNT.
- [x] **Bug 3, projection** : le raster SLBL et le masque temporaire reçoivent le système de coordonnées du MNT. Le driver et `Create` sont vérifiés (une extension inconnue ne fait plus planter l'application).
- [x] **Bug 4, annulation du SLBL** : `demFit` renvoie `DEMFIT_CANCELLED`, et le raster de sortie vide est fermé puis supprimé au lieu d'être ajouté à la carte.
- [x] **Bug 7, demi-pixel** : `PlIntOperation::ClassifyRow` utilise le centre des pixels (et la geotransform complète).
- [x] **NoData de `saveResDiffs`** : `lowest()` au lieu de `min()`.
- [x] **SLBL plus rapide** : échange de tampons et boucle parallèle (OpenMP), résultat identique. Environ 6 à 7 fois plus rapide sur un M1 Max (voir la réponse détaillée).
- [x] **Tests** : NoData, annulation, résultat de référence du SLBL, centres des pixels, `ProfileOperation` (déplacée dans `profileoperation.cpp/.h`, son `DoExport` commenté a été supprimé).

## Bugs trouvés dans vroomGIS (à corriger dans vroomGIS)

- [ ] **`vrLayerRasterGDAL::GetPixelValue` arrondit au lieu de tronquer** (`wxRound` au lieu de `floor`) : un point dans la moitié droite ou basse d'un pixel lit le pixel voisin. Les profils sont décalés d'un demi-pixel. Test désactivé : `ProfileExport.DISABLED_ReadsThePixelUnderThePoint`.
- [ ] **Altitude 0 traitée comme NoData** : sans valeur NoData déclarée, `m_oneBandNoData` vaut 0, donc une altitude de 0 m donne -9999 dans les profils.

## 1. Bugs visibles par l'utilisateur

| # | Problème | Où | Effet |
|---|---|---|---|
| 2 | **Le SLBL ignore le NoData du MNT**. `demFit` lit les pixels bruts sans appeler `GetNoDataValue()`. | `core/demutilfns.cpp:134` | Un MNT bordé de -9999 (ou d'une autre valeur NoData) tire la surface SLBL vers le bas. Le résultat est faux. |
| 3 | **Le raster SLBL et le masque temporaire n'ont ni projection ni NoData**. `SetProjection` et `SetNoDataValue` ne sont jamais appelés. | `createslbl_dlg.cpp:135, 172` | Le résultat s'ouvre sans système de coordonnées dans QGIS. |
| 4 | **Annuler le SLBL ajoute quand même un raster vide** : `demFit` s'arrête sans rien écrire, puis `OnCreateSLBL` ajoute le résultat à la carte. | `core/demutilfns.cpp:239`, `framemain.cpp:704` | Une couche remplie de zéros apparaît. |
| 6 | **Le profil n'accepte que des lignes à 2 sommets**. vroomGIS refuse `getNumPoints() != 2`, mais FOSI laisse passer n'importe quelle LineString. | `profile_dlg.cpp:173` / vroomGIS | Une polyligne produit seulement « Error computing profile ». |
| 7 | **Intersection de plans décalée d'un demi-pixel** : le calcul part du coin du pixel au lieu de son centre. | `plintoperation.cpp:216-217` | Léger décalage spatial des lignes. |

## 2. Sentry

- [x] **La base Sentry est un chemin relatif** : `".sentry-native"` (`framemain.cpp:1136`). Une application macOS lancée depuis le Finder a `/` comme dossier courant, qui n'est pas accessible en écriture. De plus, `wxFD_CHANGE_DIR` (`framemain.cpp:446`) change ce dossier à chaque ouverture de couche. Les rapports risquent de ne pas être enregistrés. Solution : utiliser `wxStandardPaths::GetUserDataDir()`.
- [x] **`sentry_options_set_debug(options, 1)` est actif en Release** (`framemain.cpp:1140`).
- [x] **Initialisation dans le constructeur de `Frame`** : les crashs survenus avant ce constructeur, ou après `sentry_close()` dans le destructeur, ne sont pas capturés. Il faut déplacer l'initialisation dans `App::OnInit()` et la fermeture dans `App::OnExit()`.
- [x] **Menus de test visibles par tous** : « Generate a crash » et « Send telemetry message! » (`framemain.cpp:237`) devraient être réservés au Debug.
- [x] **Consentement** : les rapports partent sans l'accord de l'utilisateur, et les sources sont envoyées (`--include-sources`). Une option dans les préférences serait à envisager (RGPD). C'est une décision à prendre.

## 3. Robustesse : crashs possibles et fuites

- [ ] **Pointeurs vers des couches supprimées** : `PlInt_Tool_DLG` et `ProfileView_DLG` sont non modaux et gardent des pointeurs bruts vers les couches. Si l'utilisateur ferme une couche pendant qu'un de ces dialogues est ouvert, le dialogue utilise de la mémoire libérée et l'application peut planter.
- [ ] **Fuites dans `ProfileView_DLG`** : `myFeature` n'est pas libéré sur les `continue` (lignes 69 et 75), et `myLayerResult` fuit si `Create` échoue (`profileview_dlg.cpp:80`).
- [ ] **Retours NULL non vérifiés** :
  - [x] `GetDriverByName` et `Create` dans `CreateSLBL_DLG::GetOutputRaster` et pour le masque (`createslbl_dlg.cpp:134-135, 170-172`) : une extension inconnue fait planter l'application.
  - `GetFeature` dans `Frame::OnToolModifySearch` et `Frame::OnToolModifyUpdate`.
  - `Frame::OnLayerMemoryAdd` ajoute la couche même si `Create` a échoué.
- [ ] **Fichiers temporaires à nom fixe** : `test_pling_full.tif`, `test_pling_poly.shp` et `test_pling.tif` (`plintoperation.cpp:155, 249, 352, 443`). Ils restent sur le disque et entrent en conflit si deux instances tournent en même temps. Le driver GDAL `MEM`, ou `/vsimem/`, éviterait de passer par le disque.
- [ ] **Données PROJ/GDAL** : elles sont copiées à côté de l'exécutable, mais rien dans le code n'indique ce chemin à GDAL et PROJ (`CPLSetConfigOption("GDAL_DATA", …)`, `OSRSetPROJSearchPaths`). Sous Windows, on dépend d'un `setx PROJ_LIB` lancé à la main, et `PROJ_LIB` est l'ancien nom de la variable (`PROJ_DATA` aujourd'hui).
- [x] **Mauvaise valeur NoData** dans `saveResDiffs` et `demutilopts.cpp` : `numeric_limits<float>::min()` est le plus petit float positif (≈1e-38). Il faut `lowest()`. La fonction n'est pas appelée depuis l'interface, donc sans effet aujourd'hui (`core/demutilfns.cpp:28`, `core/demutilopts.cpp:265`).

## 4. Code mort et nettoyage

- [ ] **`update.cpp/.h` et libcurl** : la vérification des mises à jour est entièrement commentée, mais l'onglet « Updates » des préférences (vérification au démarrage, proxy) est toujours affiché, et libcurl reste une dépendance directe dans `conanfile.py`. Il faut décider de réactiver cette fonction ou de la supprimer.
- [ ] **`PlIntOperation::ComputeLineSmallResolution`** (`plintoperation.cpp:304`) n'est jamais appelée. Elle a aussi un bug d'inversion de l'axe Y : `setY(top + i*px)` avec une taille de pixel positive.
- [ ] **Code commenté** : `ProfileOperation::DoExport`, `App::OnFatalException`, et presque tout `core/demutilopts.cpp` (ancienne ligne de commande avec boost). `rasterizeMask`, `planeSlopes` et `hasNoData` ne servent qu'à ce code commenté.
- [ ] **Raccourcis clavier définis deux fois** : dans `_CreateMenus` puis dans `_CreateAccelerators`, qui écrase les premiers. `accelerators.cpp/.h` (`WX_DECLARE_OBJARRAY`) peut être remplacé par un simple tableau.
- [ ] **Aide → « User Manual »** ouvre `http://www.google.ch` (`framemain.cpp:426`), et le lien du site est en `http`.
- [ ] **`App::OnInit`** appelle `CenterOnScreen()` puis `SetSize(50, 50, …)`, ce qui annule le centrage (`app.cpp:35-36`). La taille et la position de la fenêtre ne sont pas mémorisées entre deux lancements.

## 5. Pistes d'amélioration

1. [x] **Plus de tests** : SLBL avec NoData (bug 2), décalage d'un demi-pixel (bug 7), `ProfileOperation`.
2. [x] **SLBL plus rapide** : échange de deux tampons et boucle parallèle OpenMP. Reste à faire : calcul dans un thread séparé pour ne pas figer l'interface.
3. **Export des profils en CSV ou XLSX** à la place du format binaire BIFF2 de 1987. Le BIFF2 déclenche un avertissement dans Excel et limite à 65 535 lignes. De plus, `fopen` avec un chemin UTF-8 échoue sous Windows quand le chemin contient des accents.
4. **C++ moderne** :
   - `std::unique_ptr` avec les libérateurs OGR/GDAL, à la place des `new`/`Destroy` manuels ;
   - `std::vector` à la place de `CPLMalloc` ;
   - `Bind()` à la place de `Connect`/`Disconnect` et des tables d'événements ;
   - `nullptr` à la place de `NULL`.
5. **Factoriser** les gestionnaires zoom, pan et clavier, copiés à l'identique entre `Frame` et `ProfileView_DLG`.

## Ordre proposé

1. Sentry : chemin de la base, mode debug, initialisation dans `App`, menus de test réservés au Debug.
2. SLBL : NoData, projection, annulation, vérification du driver.
3. Robustesse : pointeurs vers des couches supprimées, vérifications de NULL, fichiers temporaires, chemins PROJ/GDAL.
4. Nettoyage du code mort, après la décision sur la vérification des mises à jour et libcurl.
5. Performances et modernisation.
