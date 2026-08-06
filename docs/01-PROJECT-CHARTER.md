# Project charter

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Missie

Bouw een onderhoudbare Android-fork van igawa6/Dusklight waarin spelers met hun eigen USA GameCube-disc officiële RetroAchievements voor Twilight Princess in Casual-modus kunnen behalen. De unlock wordt veroorzaakt door semantische, native waarneming van het werkelijke achievementfeit.

## Productresultaat

De release bestaat uit:

- een gepatchte Dusklight-APK voor de AYN Thor en andere ondersteunde Android ARM64-apparaten;
- een generieke `ra-core.dusk`-mod;
- een `tp-gz2e01-ra.dusk`-provider;
- een gepinde `rcheevos`-dependency;
- een gegenereerde achievementcatalogus voor Game ID 3934;
- unit-, component-, host- en on-device-tests;
- reproduceerbare build- en deployscripts;
- een update-runbook voor nieuwe igawa6-releases.

## Functionele scope

De client ondersteunt:

- login met gebruikersnaam en wachtwoord;
- omzetting naar en veilige opslag van het RA-token;
- identificatie van de USA-disc met de officiële RA-hash;
- het starten van een Casual-sessie;
- ophalen van actuele game-, set-, achievement- en badgegegevens;
- unioneren van eerder behaalde Casual- en Hardcore-unlocks zodat niets dubbel wordt ingediend;
- semantische feitdetectie;
- betrouwbare offline buffering van echte unlocks;
- retry na netwerkuitval of Android process death;
- badge- en statusweergave;
- privacyveilige diagnostiek;
- snelle mod-only deploys via ADB.

## Expliciete non-goals

Niet bouwen:

- Spectator mode;
- Hardcore mode;
- een knop of configuratie om de modus te wisselen;
- een 24 MiB GameCube RAM-shadow;
- een emulator-MMU;
- een memory inspector of memory editor;
- een mechanisme om willekeurige achievement-ID's live te awarderen;
- live synthetische tests tegen een echt RA-account;
- automatische leaderboardinzendingen in de eerste release;
- ondersteuning voor PAL, Japan, Wii of de bonuspatched hash in de eerste release;
- bundeling of verspreiding van Nintendo-assets of de ISO.

## Ontwerpprincipes

### Semantisch bewijs boven geheugenimitatie

Een achievementregel moet aantonen dat het feit werkelijk heeft plaatsgevonden. Voor permanente feiten kan de huidige save- of gamestatus voldoende zijn. Voor volgorde-, tijd-, schade- of challengevoorwaarden is een expliciete pogingstate machine nodig.

### Fail closed

Bij twijfel wordt niet ingestuurd. Voorbeelden:

- onbekende of gewijzigde serverdefinition;
- onbetrouwbare detector;
- niet-goedgekeurde gamehash;
- ontbreken van sessie of authenticatie;
- inconsistente lokale queue;
- testmodus actief;
- provider-ABI niet compatibel;
- apparaatklok of persistencefout die de intent niet betrouwbaar maakt.

### Host is generiek

De Dusklight-host bevat alleen generieke services zoals HTTP, permanente opslag, secret storage en discstreaming. Geen achievement-ID, `GZ2E01`-regel of RA-accountlogica hoort in de host.

### Provider is game-specifiek

De TP-provider kent achievement-ID's, game-events, eventbits, actorprocedures en attemptregels. Hij kent geen wachtwoord, token of servertransport.

### RA-core is game-onafhankelijk

`ra-core` beheert login, metadata, sessie, queue, netwerk en UI. Hij kent geen Twilight Princess-structuren.

### Reproduceerbaarheid

Iedere dependency wordt op tag én commit gepind. Ieder artifact krijgt versie, Git-SHA, buildtype, application ID en SHA-256 in het release-rapport.

## Kwaliteitsnorm

Een achievement mag pas live worden geactiveerd als:

- de feitdefinitie formeel is beschreven;
- de officiële serverdefinition is opgeslagen en gehasht;
- positieve en negatieve offline traces bestaan;
- crashherstel is getest waar van toepassing;
- on-device observatie minstens eenmaal is uitgevoerd;
- een reviewer of tweede onafhankelijke test de detector heeft gevalideerd;
- de mappingstatus `live-ready` is.
