# Civ Sim

> **Set the laws of several civilizations, shape the resources they share, and follow the people who turn those choices into history.**

[![Project status](https://img.shields.io/badge/Status-Game%20Design-D97706?style=flat-square)](#project-status)
[![Game type](https://img.shields.io/badge/Genre-Civilization%20Sandbox-327E65?style=flat-square)](#the-simulation-loop)
[![Language](https://img.shields.io/badge/Core-C%2B%2B17-00599C?style=flat-square)](#system-architecture)
[![Desktop](https://img.shields.io/badge/Desktop-SDL3-176EAA?style=flat-square)](#desktop-experience)
[![Toolchain](https://img.shields.io/badge/Build-CMake%20%2B%20Ninja-475569?style=flat-square)](#developer-setup)
[![Verification](https://img.shields.io/badge/Tests-CTest%20%2B%20Clang-7957A8?style=flat-square)](#verification)

**Why is a mining town losing people just as it opens a second mine?**

Follow the river upstream. A poor harvest has left the farming towns with less grain to sell. Their council has voted to keep a winter reserve. The last barge brought back just 10 sacks of grain for a town that needed 30. A miner can earn twice her old wage and still have trouble feeding her family.

**Civ Sim** (`civ_sim`) is a proposed desktop simulation game where you can rewind that story. Give the farms better soil. Change who can release the grain reserve. Let families settle across the river. Run the same world again and watch where people build their homes, which towns grow, and who controls the crossing.

## Project Status

**Early development.** The headless C++17 library creates an empty world in spring of year one. There is no playable build yet. The controls, screens and simulation rules below describe the intended experience. The valley, its inhabitants and the numbers in the examples are fictional.

---

## Table of Contents

1. [The Simulation Loop](#the-simulation-loop)
2. [One World, Three Civilizations](#one-world-three-civilizations)
3. [World Editor and Resources](#world-editor-and-resources)
4. [Government, Economy and Social Policy](#government-economy-and-social-policy)
5. [People and Households](#people-and-households)
6. [Growth and Expansion](#growth-and-expansion)
7. [Trade, Diplomacy and Conflict](#trade-diplomacy-and-conflict)
8. [A Winter on the River](#a-winter-on-the-river)
9. [Desktop Experience](#desktop-experience)
10. [System Architecture](#system-architecture)
11. [Developer Setup](#developer-setup)
12. [Verification](#verification)

---

## The Simulation Loop

Start with a question. **Can two neighbors share a fertile valley if only one of them controls the river crossing?** Place their settlements, set their rules, then let the world run. Pause at the first sign of trouble and look at the same event from both banks.

```mermaid
flowchart TD
    WORLD["Place resources and settlements"] --> LAWS["Set each civilization's rules"]
    LAWS --> RUN["Advance time"]
    RUN --> WATCH["Inspect a change"]
    WATCH --> TRACE["Trace earlier decisions"]
    TRACE --> CHOICE{"Try a change?"}
    CHOICE -->|No| RUN
    CHOICE -->|Yes| REPLAY["Rewind and edit one input"]
    REPLAY --> RUN

    style WORLD fill:#163525,stroke:#86c89e,color:#e4ffec
    style RUN fill:#183456,stroke:#87befa,color:#ebf5ff
    style REPLAY fill:#493510,stroke:#edbe62,color:#fff4ce
```

| You decide | The simulation works out | Look for |
|---|---|---|
| Where food, timber, water and ore are available | Which places can support a settlement and what they can produce | A new town beside a formerly empty stretch of river |
| Who governs and how decisions pass | Which proposals take effect, for whom and when | A relief shipment delayed by a council vote |
| Who owns land, pays taxes and trades | Which households keep a surplus and which depend on imports | A wealthy town with an empty market |
| Who can study, move and claim assistance | How different people gain skills, find work and settle | A generation of apprentices moving beyond the capital |

The interesting result might be a thriving port, an abandoned capital or a frontier that stays quiet for a century. Pick the outcome you want to understand and compare it across runs.

---

## One World, Three Civilizations

The **Alder Valley** is a small example world. Reedbank grows grain upstream. Ironfell mines ore in the eastern hills. Between them, the ferries of Crosswater carry almost everything that neither neighbor can produce at home.

```mermaid
flowchart LR
    REED["Reedbank<br/>Floodplain farms"] <-->|Grain and tools| CROSS["Crosswater<br/>Ferry port"]
    CROSS <-->|Grain and tools| IRON["Ironfell<br/>Mines and forges"]
    REED -.->|Proposed road| FORD["South Ford"]
    FORD -.->|Bypass the ferries| IRON

    style REED fill:#1b3b2b,stroke:#80c99a,color:#e4ffec
    style CROSS fill:#173755,stroke:#83bcf4,color:#eaf6ff
    style IRON fill:#492e25,stroke:#f2a77b,color:#fff0d9
    style FORD fill:#363045,stroke:#cbb0ee,color:#f3ecff
```

| Civilization | Government | Economic rules | Social policy | A reason to care about the ford |
|---|---|---|---|---|
| **Reedbank** | Village councils vote on common stores | Family farms sell grain after local needs and reserves are covered | Every resident can draw a winter ration | A cheaper road could earn farmers more for each sack |
| **Crosswater** | A federation of port towns sets tolls | Ferry crews pay a share of fares into a common treasury | Port dues fund apprenticeships for new arrivals | A bypass could empty the treasury that pays the teachers |
| **Ironfell** | A central governor approves new settlements | Public mines supply independent workshops | Mining households receive housing near their place of work | A second food route could support a permanent town in the hills |

**South Ford** starts unoccupied. Place timber beside the crossing and the cost of building there changes. Move the timber upstream and the ferry crews may keep their advantage. The same patch of ground matters to all three civilizations for different reasons.

---

## World Editor and Resources

Edit the world before settling it, or pause a running world to make a dated change. A resource belongs to a place. The people who benefit from it depend on access, equipment, labor and the rules of the surrounding settlements.

| Resource | What you can change | What to watch |
|---|---|---|
| **Fresh water** | Add a spring, change its flow or dry it up | Irrigation, the size of nearby towns and demand downstream |
| **Farmland** | Paint fertile soil or adjust the yield of existing fields | Harvests, winter stores, food prices and migration |
| **Timber** | Plant a forest, thin its stock or alter regrowth | Construction, fuel, shipbuilding and the distance crews travel |
| **Ore** | Move a deposit, change its remaining quantity or exhaust it | Mining jobs, tool supply and abandoned settlements |
| **Fish** | Change the size of a fishery or how quickly it recovers | Coastal diets, fishing rights and pressure on neighboring waters |

```mermaid
flowchart TD
    EDIT["Select a region and resource"] --> CHANGE{"Which property changes?"}
    CHANGE -->|Location| ACCESS["Recheck access and travel distance"]
    CHANGE -->|Remaining stock| LIMIT["Recheck what can be taken"]
    CHANGE -->|Yield or regrowth| FUTURE["Update future production"]
    ACCESS --> WORK["Apply available labor and equipment"]
    LIMIT --> WORK
    FUTURE --> WORK
    WORK --> GOODS["Deliver output to local stores"]
    GOODS --> USE["Consume, reserve or trade"]
    WORK --> LAND["Record depletion and renewal"]
    LAND --> NEXT["Next season's resource map"]
```

A forest and a lumberyard have separate inventories. If you remove the trees at South Ford, the planks already stacked at the ferry remain available. The first clue that something has changed may be the price of the **next** bridge.

---

## Government, Economy and Social Policy

Give each civilization its own answers to three questions. **Who can act? Who pays? Who benefits?** Mix the answers freely. Two elected councils can govern places with very different property rights, schools and standards of living.

| Area | Example settings | Consequences worth following |
|---|---|---|
| **Government** | Appointed governor, elected council or local assemblies. Set voting rights, veto powers and emergency authority. | Who decides to open a granary, how long approval takes and which districts have a voice |
| **Economy** | Private or common land, production taxes, price rules, import duties, public works and reserve targets | Household income after tax, goods left for export and money available for services |
| **Social policy** | Residency rights, access to education, relief eligibility, housing rules and freedom of movement | Who can take a skilled job, receive a ration or start a household across the border |

### Who can open the granary?

Reedbank has enough grain to help Ironfell. Whether anyone can send it in time depends on the authority granted to the people running the stores.

```mermaid
flowchart TD
    ASK["Ironfell asks for grain"] --> POWER{"Who decides?"}
    POWER -->|Storekeeper| CHECK{"Reserve intact?"}
    POWER -->|Village councils| VOTE{"Exception approved?"}
    CHECK -->|No| HOLD["Keep the reserve"]
    CHECK -->|Yes| OFFER["Offer the available grain"]
    VOTE -->|Approved| RELEASE["Permit a draw from the reserve"]
    VOTE -->|Rejected| DECLINE["Decline the request"]
    VOTE -->|Still debating| WAIT["Miss the next ferry"]
    RELEASE --> OFFER
    OFFER --> ACCESS["Apply Ironfell's ration rules"]

    style OFFER fill:#173c2c,stroke:#86c89e,color:#e4ffec
    style HOLD fill:#493510,stroke:#edbe62,color:#fff4ce
    style WAIT fill:#4a2531,stroke:#ee91a5,color:#ffeaf0
```

A shipment arriving in Ironfell settles the trade question. It leaves a social question open. If only registered mining families qualify for relief, what happens to the people who unload the grain?

---

## People and Households

A population total can hide a town coming apart. Imagine forty miners move to Ironfell in the same season that forty experienced farmers leave. The town still has 200 workers, but it has lost two thirds of its growers.

| Main occupation in Ironfell | Before | After | What changes |
|---|---:|---:|---|
| Growers | 60 | 20 | Fewer hands and less local knowledge for the next planting |
| Miners | 40 | 80 | A second shift becomes possible at the mine |
| Smiths, carriers and other workers | 100 | 100 | The same crews must move more ore and bring in more food |
| **Total workers** | **200** | **200** | **Greater dependence on the river** |

The proposed population view lets you move between a person, the household they share and the wider population. Start with the mix of ages, occupations, skills and households in each settlement, then follow how births, deaths, learning and migration change that mix.

```mermaid
erDiagram
    CIVILIZATION ||--o{ SETTLEMENT : governs
    SETTLEMENT ||--o{ HOUSEHOLD : houses
    HOUSEHOLD ||--|{ PERSON : includes
    PERSON }o--o{ SKILL : learns
    SETTLEMENT ||--o{ WORKPLACE : supports
    WORKPLACE o|--o{ PERSON : employs
    SETTLEMENT ||--o{ STORE : maintains
    STORE }o--o{ GOOD : holds
```

### Three people watching the same ferry

| Resident | What matters at home | What a grain shortage could change |
|---|---|---|
| **Mara**, an Ironfell miner | Her mine provides a house. She supports a child and has little stored food. | Free housing makes staying attractive until the market runs out of grain. A ration may buy another season. |
| **Tavi**, a Crosswater apprentice | The port pays for training from ferry tolls. | Fewer shipments put the next intake at risk. A workshop in Ironfell may offer paid work sooner. |
| **Oren**, a Reedbank farmer | His family owns a field and rents tools at planting time. | Keeping grain at home protects his family this winter. Lost export earnings could put a replacement plow out of reach. |

People in the same town can disagree about the same law. A useful population view should let you see **which households gained, which lost, and which moved away**.

---

## Growth and Expansion

A larger population, a larger town and a larger territory are three different outcomes. Ironfell could house more families in its capital, build a settlement at South Ford, or claim both banks while very few people live there.

| Change | What to count | A question to ask |
|---|---|---|
| **Natural growth** | Births minus deaths | Can the settlement support the next generation? |
| **Migration** | Arrivals minus departures, with origins and destinations | Did Ironfell gain residents from another town or from another civilization? |
| **Settlement** | Occupied homes, filled jobs and access to supplies | Has the seasonal work camp become a place where families stay year-round? |
| **Territorial expansion** | Land claimed, land governed and disputed regions | Can the government supply and administer the territory it claims? |

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Unsettled
    Unsettled --> Camp : Workers arrive
    Camp --> Village : Families stay
    Camp --> Unsettled : Crews leave
    Village --> Town : Trade grows
    Town --> Village : Jobs vanish
    Village --> Abandoned : Last family leaves
    Abandoned --> Camp : Road reopens
```

**Follow South Ford over time.** The first arrivals might be woodcutters. A boatbuilder follows, then a family that grows food for the crews. If a road diverts enough trade from Crosswater, the settlement could attract a customs office. A boundary dispute might begin years after the first house goes up.

A useful check on any population chart is the balance at the end of the period.

```
Closing population = opening population + births - deaths + arrivals - departures
```

Moving a family from Ironfell to Reedbank changes both civilizations' totals. Across the whole valley, the move contributes **zero** net growth.

---

## Trade, Diplomacy and Conflict

Every civilization can act on its own needs. A government short of food might bid for imports, ask for relief, loosen residency rules so people can move, or seek control of farmland. Each response changes the options available to its neighbors.

```mermaid
sequenceDiagram
    participant I as Ironfell
    participant C as Crosswater
    participant R as Reedbank
    I->>R: Offer forged tools for grain
    R->>R: Check local needs and winter stores
    R-->>I: Quote the exportable quantity
    I->>C: Request ferry space
    C-->>I: Quote toll and available capacity
    alt Both sides accept and a ferry is available
        R->>C: Load grain
        C->>I: Deliver cargo and collect toll
        I->>R: Send the agreed tools back
    else No shipment agreed
        I->>I: Draw on stores or seek another supplier
        C->>C: Record the lost fare
    end
```

| Interaction | How it might begin | What could change next |
|---|---|---|
| **Trade** | Ironfell offers tools for Reedbank grain | Regular orders support a larger port and more workshops |
| **Migration** | Reedbank needs hands at harvest time | Seasonal workers put down roots if local residency rules allow it |
| **Cooperation** | All three towns need a reliable winter crossing | A shared bridge lowers transport costs and cuts ferry income |
| **Diplomacy** | Crosswater asks for compensation for lost tolls | The neighbors negotiate maintenance fees or passage rights |
| **Conflict** | Two governments claim the same ford | A blockade interrupts trade, displaces residents and makes a settlement harder to supply |

A border can matter even when nobody moves it. Close one crossing and watch the effects travel through the price of bread, the port's school budget and the number of families willing to stay in the hills.

---

## A Winter on the River

Here is a small experiment you could run in the proposed sandbox. **Did Ironfell go hungry because of the harvest or because of Reedbank's reserve law?**

Start each run just before harvest. Reedbank needs **80 sacks** for its residents. Ironfell needs **30 sacks** from abroad. Crosswater can carry **30 sacks** before winter. Assume no opening stocks, no losses, enough tools to pay for the shipment and no other suppliers.

```mermaid
flowchart TD
    HARVEST["Run B · 100 sacks harvested"] --> LOCAL["80 feed Reedbank"]
    HARVEST --> RULE["10 stay in reserve"]
    HARVEST --> BOAT["10 go to Ironfell"]
    BOAT --> MARKET["20 sacks short"]
    NEED["Ironfell needs 30"] --> MARKET

    style RULE fill:#493510,stroke:#edbe62,color:#fff4ce
    style BOAT fill:#173755,stroke:#83bcf4,color:#eaf6ff
    style MARKET fill:#4a2531,stroke:#ee91a5,color:#ffeaf0
```

| Run | Harvest | Local use | Reserve kept | Delivered to Ironfell | Ironfell shortfall |
|---|---:|---:|---:|---:|---:|
| **A · Usual harvest** | 120 | 80 | 10 | **30** | **0** |
| **B · Lower field yield** | 100 | 80 | 10 | **10** | **20** |
| **C · Same poor harvest, reserve released** | 100 | 80 | 0 | **20** | **10** |

```mermaid
xychart-beta
    title "Grain delivered to Ironfell before winter"
    x-axis ["A Usual harvest", "B Poor harvest", "C Reserve released"]
    y-axis "Sacks delivered" 0 --> 30
    bar [30, 10, 20]
```

**Compare A with B.** Reducing the harvest by 20 sacks takes 20 sacks off the ferry. Crosswater still has room on board. Adding another ferry would leave Ironfell just as hungry.

**Compare B with C.** Releasing the reserve cuts the shortage in half. Ten sacks are still missing, and Reedbank now has nothing set aside if the next harvest is late.

**Follow Mara home.** In run C, who gets the twenty sacks? Try distributing them by household size, then by employment at the mine. The cargo and population totals can match while different families decide to leave.

These numbers are a worked example. The calculation uses `min(demand, ferry capacity, max(0, harvest - local use - reserve))`. Later changes in prices, migration and settlement are questions for the simulation.

---

## Desktop Experience

The proposed **SDL3 desktop** centers on the world map. Pause the clock, select a town and follow a shipment back to the rule that affected it. Keep the same date and selection when switching views so that a map marker, a household budget and a law can tell different parts of the same story.

```mermaid
flowchart TD
    MAP["Alder Valley · Winter"] --> TOWN["Select Ironfell"]
    TOWN --> FOOD["Market · 20 sacks short"]
    TOWN --> PEOPLE["Households · Who can get a ration?"]
    FOOD --> TRIP["Last ferry · 10 of 30 spaces used"]
    TRIP --> FARM["Reedbank · Harvest fell to 100"]
    TRIP --> RULE["Council · 10 sacks held in reserve"]
    RULE --> COMPARE["Replay with a reserve release"]
    COMPARE --> RESULT["Compare the two winters"]

    style FOOD fill:#4a2531,stroke:#ee91a5,color:#ffeaf0
    style RESULT fill:#173c2c,stroke:#86c89e,color:#e4ffec
```

| View | What you can do |
|---|---|
| **World editor** | Set starting populations, locate settlements and paint resource patches. Preview the affected area before applying a change. |
| **World map** | Switch between terrain, resources, population, trade routes and political control. Pause, step forward or change speed. |
| **Civilization** | Compare rules, treasury balances, public services, production and relations with neighbors. Inspect when a law took effect. |
| **Settlement** | Follow goods from source to market. Check vacancies, housing, available food and arrivals against departures. |
| **Population** | Break down residents by age, occupation, skills and household circumstances. Select a family to follow its history. |
| **History and comparison** | Jump to a recorded event, restore a checkpoint and place the results of two runs side by side at the same date. |

---

## System Architecture

The planned implementation follows `fant_game`. A **C++17 simulation core** owns the world. A thin **SDL3 platform layer** translates player input, drives the clock and draws the results. The same valley should produce the same winter on a desktop and in a headless test.

```mermaid
flowchart TB
    subgraph SHELL["src/platform_sdl3 · Desktop"]
        EVENTS["SDL3 input and editor"]
        CLOCK["Frame clock and speed controls"]
        VIEW["Map, panels and charts"]
        FILES["Scenario and replay files"]
    end
    subgraph CORE["src/game_core · C++17"]
        INPUT["Validate dated commands"]
        STEP["Advance one simulation step"]
        STATE["People, land, laws and stores"]
        OUTPUT["World snapshot and event history"]
        INPUT --> STEP
        STEP --> STATE
        STATE --> OUTPUT
    end
    EVENTS --> INPUT
    CLOCK -->|Step count| STEP
    FILES -->|Scenario data| INPUT
    OUTPUT --> VIEW
    OUTPUT -->|Save data| FILES
    TESTS["Headless CTest scenarios"] --> INPUT
    OUTPUT --> TESTS

    style SHELL fill:#73b5ed18,stroke:#498dca
    style CORE fill:#76c99318,stroke:#4a9b6a
```

### How a season advances

All civilizations share the same clock. If two towns request the final ferry space, the outcome should depend on the allocation rule in effect that season. Changing the order in which towns appear on screen should have no effect.

```mermaid
flowchart TD
    OPEN["Read the shared world"] --> APPLY["Apply scheduled changes"]
    APPLY --> PRODUCE["Calculate production"]
    APPLY --> COLLECT["Collect requests"]
    PRODUCE --> RESOLVE["Allocate goods and routes"]
    COLLECT --> RESOLVE
    RESOLVE --> SETTLE["Update people and places"]
    SETTLE --> RECORD["Record the new state"]
    RECORD -->|Next step| OPEN
```

| Planned location | Responsibility | Boundary |
|---|---|---|
| `src/game_core/` | Rules, fixed simulation steps, population, resources and interactions | Bounded storage after initialization, explicit error results, no exceptions or RTTI. Independent of SDL3, graphics, files and the operating system. |
| `src/platform_sdl3/` | Window, input, timing, drawing and file access | Submit commands and display the results. All civilizations use the same rules in the core. |
| `tests/` | Small worlds with known outcomes, replay checks and SDL3 integration tests | Run simulation checks without opening a window. Use scratch data for saves and replays. |

For repeatable comparisons, keep the starting world, simulation version, random seed and dated player actions together. Replaying the same inputs should reproduce the same history. Changing just one law gives you a useful comparison.

---

## Developer Setup

### Checks available today

Run these from the repository root in Windows PowerShell. The first validates the repository workflow. The second checks the configured simulation boundary and reports how many source files it found.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\check-workflow-health.ps1 -Strict
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\check-boundary.ps1
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
```

### Game toolchain

| Tool | Role |
|---|---|
| **C++17** | Game and platform code |
| **SDL3** | Planned for the desktop window, input, timing and rendering |
| **CMake 3.24+ and Ninja** | Configure targets, generate the compilation database and build the game |
| **CTest** | Run automated simulation and platform tests |
| **clang-format and clang-tidy** | Check formatting and analyze the strict simulation core |

The commands below build the static `game_core` library and run its build checks without SDL3. To build only the library, add `-DBUILD_TESTING=OFF` when configuring a separate build directory and omit the CTest step.

```powershell
cmake -B build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmake --build build -j
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

ctest --test-dir build --output-on-failure --no-tests=error
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
```

### Modified MISRA game profile

The core requires a GCC or Clang toolchain with GNU-style flags. Its private compile options disable exceptions and RTTI and treat warnings as errors. The `game_core_strict_options` test checks every core compile command and verifies that a separate consumer can include `world.hpp` without inheriting those flags.

Run the clang-tidy command in [AGENTS.md](AGENTS.md) after configuring the build. The analyzer checks core sources and headers. Reviewers still need to verify that memory stays bounded, no heap allocation occurs after initialization, loops have explicit limits, and state changes are deterministic.

---

## Verification

The Alder Valley example gives the game a set of small, checkable predictions. These are proposed test cases for the future engine.

| Scenario | Expected result |
|---|---|
| **Grain balance** | In winter B, 80 sacks consumed, 10 reserved and 10 exported account for the entire 100-sack harvest. |
| **Exact threshold** | With 80 sacks for local use and a 10-sack reserve, a harvest of 90 allows zero exports. A harvest of 91 allows one. |
| **Shared capacity** | If two buyers each request 20 spaces on a 30-space ferry, their combined allocation cannot exceed 30. |
| **Migration** | A family of four moving across the border subtracts four residents from its origin and adds four at its destination. |
| **Resource editing** | Removing a forest leaves stored timber intact. An explicit zero stock is valid. Missing required input produces an error. |
| **Replay** | Repeating the same world, seed, version and commands at a different display speed produces the same state at the same simulation date. |

For project conventions, see [AGENTS.md](AGENTS.md). The [architecture log](PROGRESS.md) records what exists, the [domain rules](docs/memory/domain-rules.md) capture the game premise, and the [boundary configuration](.ai/boundary-rules.json) defines which dependencies stay outside the core.

[Back to top](#civ-sim)
