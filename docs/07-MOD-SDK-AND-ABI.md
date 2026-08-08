# Mod-SDK en ABI

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## `.dusk`-bundel

Een `.dusk`-bestand is een ZIP met minimaal `mod.json` en optioneel een platformspecifieke native bibliotheek. Voor Android ARM64 genereert de SDK een naam op basis van systeem en architectuur, doorgaans `android-aarch64.so`.

Een code-mod exporteert:

```cpp
MOD_EXPORT ModResult mod_initialize(ModError*);
MOD_EXPORT ModResult mod_update(ModError*);
MOD_EXPORT ModResult mod_shutdown(ModError*);
```

Alle drie zijn verplicht.

## Standalone Android-modbuild

Een out-of-tree Android-mod moet tegen de exact bijpassende `libmain.so` linken via `DUSK_GAME_SOLIB`. Voorbeeld:

```bash
cmake -S mods/ra_core -B build/mod-ra-core-arm64 \
  -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-28 \
  -DDUSK_DIR="$PWD/src/dusklight" \
  -DDUSK_GAME_SOLIB="$PWD/src/dusklight/build/android-arm64/Binaries/libmain.so"
cmake --build build/mod-ra-core-arm64
```

Een mod gebouwd tegen een andere host-SHA is niet automatisch veilig. Neem host build-ID en vereiste serviceversies op in diagnostics.

## Service-ABI

Services zijn C-structs met function pointers. Regels:

- geen STL-types over de ABI;
- vaste integergroottes;
- caller- of providerownership expliciet;
- callbacks specificeren thread en lifetime;
- `struct_size`, major en minor aanwezig;
- nieuwe velden alleen achteraan;
- strings zijn UTF-8 en hebben vastgelegde geldigheidsduur;
- errors gebruiken `ModResult` plus optionele messagebuffer;
- geen exception over de ABI.

## `RaAwardService`

`ra-core` exporteert een deferred of statische service. De TP-provider importeert hem als vereiste dependency. De service biedt minimaal:

- providerregistratie met game-ID, gamehash en mappingcatalogus;
- sessionstatus;
- lookup of achievement remote/pending/unmapped is;
- factsubmission;
- optionele progressupdate voor lokale UI;
- providerunregister.

## Hostservices

Nieuwe hostservices:

- `HttpService@1`
- `PersistentStorageService@1`
- `SecretStorageService@1`
- `DiscService@1`
- `HttpService@1` (required minor `>=1`)
- `PersistentStorageService@1`
- `SecretStorageService@1`

`ra-core` imports exactly `HostService@2`, `DiscService@1`, `HttpService@1` minor 1,
`PersistentStorageService@1`, and `SecretStorageService@1`. Provider mappings are append-only
v1 C ABI data with struct size, nonzero achievement ID, and 32 raw SHA-256 bytes.

Zij zijn game- en RA-onafhankelijk en krijgen contracttests met een kleine testmod.

## Dependencyvolgorde

`ra-core` moet vóór de TP-provider initialiseren. De provider declareert de `RaAwardService` als required import. De loader sorteert providers vóór importers en sluit in omgekeerde volgorde af.

## Hot reload

Hot reload is toegestaan in debug wanneer:

- er geen echte award in flight is;
- de intentqueue eerst durable is;
- callbacks worden verwijderd;
- workers zijn gestopt;
- provider attemptstate expliciet wordt gereset of hersteld.

In productie wordt hot reload van beide RA-mods uitgeschakeld of verborgen om halverwege een achievementpoging geen ambiguïteit te creëren.
# M5B award ABI

The award service is minor version 2. `RaMappingDefinition` is a frozen 40-byte
v1 array element. Submission metadata is an optional, append-only parallel tail
on `RaProviderDesc`, gated independently by the descriptor `struct_size`.
`submit_fact` accepts a validated provider fact for local durable storage only;
`MOD_OK` means the existing IntentStore write completed. It does not send an
award request or perform retry, reconciliation, ping, catalog, or unlock
transport.
