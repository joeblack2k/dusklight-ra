# RetroAchievements Game 3934 — openbare baseline

> Document set version: 1.0  
> Snapshotdatum: 5 augustus 2026  
> Runtimecatalogus via `rcheevos fetch_game_sets` blijft altijd leidend.

## Identiteit

```text
Game: The Legend of Zelda: Twilight Princess
Platform: GameCube
RetroAchievements Game ID: 3934
Base set: 149 achievements
Base points: 1.400
Missable-filter op openbare pagina: 60
Leaderboards: 18
Achievements beschikbaar sinds: 15 juli 2024
```

## Hashes

```text
USA base:
0d02d0c796d09d6df9109ffba0dca877

Bonus subset patch:
be14f197a38720e8b8bc7717c7b2ad38
```

Release 1 activeert alleen de USA-basehash. De bonuspatched hash wordt expliciet geweigerd.

## Openbare voorbeelden uit het begin van de set

Deze lijst is geen implementatiecatalogus en bevat bewust geen gegokte achievement-ID's. De catalogustool haalt de actuele IDs, definitions, points en badges na login op.

1. `The Hero of Puppies` — een specifieke interactie met een puppy; edge/interaction detector.
2. `Smiling Politely` — herhaalde pumpkin-interactie tot een NPC-reactie; sequence/counter detector.
3. `Pump up the King!` — een Ordon Pumpkin opnieuw laten groeien; state transition.
4. `What's the Matter, McFly? Chicken??` — controle over een Cucco verkrijgen; actor/control edge.
5. `Buzz Off!` — een specifieke NPC-gebeurtenis met Hanch waarnemen; scripted event.
6. `Doing Anything for Money` — een gele Rupee verkrijgen vóór Gale Boomerang; ordered state/edge.
7. `The House of Slingshot` — de slingshot kopen; purchase/item edge.
8. `I'm Just Winging It` — een samengestelde Trill-interactie; sequence state machine.
9. `My Nestegg` — minimaal bedrag betalen zonder iets te nemen; shop attempt.
10. `Cheeep, Cheep Cheep Cheep, Cheeeeeep` — aankoop met exact één Rupee betaling; shop attempt.
11. `Flew the Coop` — vijandschap met Trill veroorzaken en met één Rupee herstellen; sequence attempt.
12. `Link Is the GOAT!` — twee goat escape-events stoppen; cumulative counter.
13. `You Herd Me!` — goat herding binnen één minuut; timed attempt.
14. `What Happened Here?` — alle betreffende ghost stories in één sessie; session sequence.
15. `Courage Need Not Be Remembered` — progression event rond Midna volgen; progression edge/state.
16. `You Unlock This Door with the Key of Imagination` — Faron Tears of Light voltooien; progression aggregate.
17. `Spank the Monkey` — Ook verslaan zonder schade en met een beperking op boomerangthrows; multi-condition attempt.
18. `Don't Spit at Dinner Time` — Diababa verslaan zonder schade en zonder poison-spit; multi-condition attempt.
19. `Forest Treasure` — alle chests in Forest Temple openen; dungeon aggregate.
20. `Eyes On the Prize` — Fused Shadow in Forest Temple verkrijgen; item/progression edge.

## Architectuurgevolg

De voorbeelden bewijzen dat alleen eindstatus niet voldoende is. De provider heeft nodig:

- duurzame save- en inventorywaarneming;
- NPC- en actorinteractie-events;
- shop transaction attempts;
- timers;
- session-scoped counters;
- boss attempt state machines;
- damage- en attackeventregistratie;
- ordered conditions zoals “vóór item X”.

Daarom moet de gegenereerde catalogus alle 149 achievements classificeren voordat volledige implementatie wordt geclaimd.

## Leaderboards

De openbare pagina toont onder meer speedrunleaderboards voor Diababa, Fyrus, Morpheel, Stallord en Blizzeta. Release 1 verstuurt geen leaderboardresultaten. De catalogustool neemt alle 18 op met status `deferred`.

## Primaire bronnen

- https://retroachievements.org/game/3934
- https://retroachievements.org/game/3934/hashes
