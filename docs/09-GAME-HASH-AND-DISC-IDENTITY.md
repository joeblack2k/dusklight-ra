# Gamehash en discidentiteit

> Document set version: 1.0  
> Baseline: `igawa6/dusklight` branch `dual-screen-v2`, commit `0e181e7f201cdad2430b4c9a974984ee95d3078f`  
> Baseline release: `v1.4.1-ds-2.6`  
> RetroAchievements library baseline: `rcheevos v12.4.0`  
> Supported game: The Legend of Zelda: Twilight Princess, GameCube USA, `GZ2E01`  
> RetroAchievements mode: **Casual only**. Spectator and Hardcore are prohibited for this project.  

## Vereiste identiteit

De provider ondersteunt uitsluitend:

```text
Platform: GameCube
Disc ID: GZ2E01
RetroAchievements game: 3934
RetroAchievements base hash: 0d02d0c796d09d6df9109ffba0dca877
```

De afzonderlijke bonuspatched hash wordt niet geaccepteerd in release 1.

## Twee verschillende hashes

Dusklight gebruikt intern een XXH3-128-validatie over de discstream. RetroAchievements gebruikt zijn eigen GameCube-hashalgoritme uit `rcheevos/rhash`. De waarden zijn niet uitwisselbaar.

Regel:

- Dusklight-inspectie bepaalt of de image een ondersteunde TP-disc lijkt;
- `rhash` bepaalt welke RetroAchievements-game en hash wordt gebruikt;
- alleen een match met de expliciete allowlist activeert awards.

## `rhash-cli`

Maak een hosttool die:

```text
rhash-cli --console gamecube --input <iso>
```

uitvoert en JSON schrijft:

```json
{
  "console": "GameCube",
  "disc_id": "GZ2E01",
  "ra_hash": "0d02d0c796d09d6df9109ffba0dca877",
  "supported": true
}
```

De tool logt standaard niet het volledige pad. Exitcodes:

- `0`: ondersteunde hash;
- `2`: valide GameCube-image maar onbekende hash;
- `3`: verkeerde game-ID;
- `4`: lees- of formatfout.

## Runtimehash

De Android-client berekent de hash via `DiscService`, zodat later ook RVZ of andere door NOD ondersteunde containers naar dezelfde logische discbytes kunnen worden vertaald. De initiële ISO kan eventueel direct worden gelezen, maar de productarchitectuur gebruikt logical-disc access.

## Cache

Hashcachekey bevat:

- canonical input identity of NOD media generation;
- bestandsgrootte;
- mtime wanneer een hostpad beschikbaar is;
- eerste en laatste samplehash ter detectie van vervanging;
- hash-algoritmeversie.

De runtime vertrouwt geen cache wanneer een van deze velden wijzigt.

## Fail-closed gedrag

Bij onbekende hash:

- game blijft speelbaar;
- RA-core toont `Unsupported disc hash`;
- geen sessie wordt gestart;
- geen pending intent wordt verzonden;
- provider mag facts observeren voor lokale diagnostiek, maar markeert ze niet als awardable.
