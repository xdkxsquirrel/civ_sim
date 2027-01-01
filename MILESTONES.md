# Civ Sim milestones and issues

**60 proposed milestones · 246 draft issues** for [Civ Sim](README.md). The numbers below are local planning references.

- [M01–M06 · First playable winter](#first-playable-winter)
- [M07–M14 · Custom worlds and resources](#custom-worlds-and-resources)
- [M15–M20 · People and livelihoods](#people-and-livelihoods)
- [M21–M29 · Government, markets and social policy](#government-markets-and-social-policy)
- [M30–M35 · Travel and trade](#travel-and-trade)
- [M36–M41 · Migration and expansion](#migration-and-expansion)
- [M42–M46 · Diplomacy and conflict](#diplomacy-and-conflict)
- [M47–M54 · History, saves and comparisons](#history-saves-and-comparisons)
- [M55–M60 · Playtesting and desktop release](#playtesting-and-desktop-release)

## First playable winter

### M01 · Headless build

Run the first simulation test without opening a window.

- [ ] `01.1` **C++17 project** — Build a small `game_core` library with CMake and Ninja.
- [ ] `01.2` **Strict core** — Enable warnings as errors and disable exceptions and RTTI in `game_core`.
- [ ] `01.3` **First CTest case** — Check that a new world starts with an empty population and a valid date.
- [ ] `01.4` **Build checks** — Run formatting, clang-tidy and boundary checks against the first sources in CI.

### M02 · One clock for every civilization

Advance the same world one season at a time, regardless of display speed.

- [ ] `02.1` **Season calendar** — Advance spring through winter and roll over to the next year.
- [ ] `02.2` **Repeatable randomness** — Give each world a seed and reproduce its first sequence of random draws.
- [ ] `02.3` **Dated commands** — Queue validated changes in a stable order and reject past dates or a full queue.
- [ ] `02.4` **Season update** — Read one opening state and publish the next only after every settlement finishes.
- [ ] `02.5` **Season events** — Record dated changes in a bounded history so a player can later trace a decision.

### M03 · The Alder Valley scenario

Give three civilizations a shared river and a reason to use it.

- [ ] `03.1` **World records** — Assign stable IDs to regions, settlements and civilizations within fixed capacities.
- [ ] `03.2` **Settlement placement** — Link a town to its region and government, rejecting duplicates and missing owners.
- [ ] `03.3` **Valley layout** — Place Reedbank, Crosswater and Ironfell along the river and leave South Ford open.
- [ ] `03.4` **Winter inputs** — Set the starting harvest, local needs, reserve target, import demand and ferry capacity.

### M04 · The first grain shipment

Reproduce all three winters from the game README in a headless run.

- [ ] `04.1` **Local allocation** — Feed Reedbank first, then protect as much of its reserve as the harvest allows.
- [ ] `04.2` **Export limit** — Cap the grain shipment by surplus, ferry space and Ironfell’s unmet demand.
- [ ] `04.3` **Delivery ledger** — Debit the exporter once and record the recipient’s remaining shortage.
- [ ] `04.4` **Winter checks** — Verify deliveries of 30, 10 and 20 sacks in runs A, B and C. Harvests of 90 and 91 sacks should allow exports of 0 and 1.

### M05 · SDL3 valley view

Open the desktop game and inspect the starting valley.

- [ ] `05.1` **Desktop target** — Link SDL3 to the platform layer and keep the simulation library independent.
- [ ] `05.2` **Window lifecycle** — Open, resize and close the window and handle initialization failures.
- [ ] `05.3` **Map drawing** — Draw the river, four locations and ferry connections from the world snapshot.
- [ ] `05.4` **Town labels** — Draw town names from a small font atlas and mark the selected location.
- [ ] `05.5` **Location picker** — Translate a click into the correct region ID, including after resizing.

### M06 · A playable winter

Change one input, send the ferry and see who goes hungry.

- [ ] `06.1` **Winter controls** — Let the player set field yield and the reserve target while paused.
- [ ] `06.2` **Run one winter** — Submit the edits and advance to the delivery result on a button press.
- [ ] `06.3` **Results panel** — Show grain eaten, held, delivered and missing beside the selected town.
- [ ] `06.4` **Try again** — Reset to the same preharvest state without carrying over the previous shipment.
- [ ] `06.5` **Playthrough check** — Drive the controls through winters A, B and C and verify the displayed totals.

## Custom worlds and resources

### M07 · Continuous play

Watch a valley run for several years without losing track of the seasons.

- [ ] `07.1` **Recurring harvests** — Carry unused grain forward and produce a new crop at the next harvest.
- [ ] `07.2` **Seasonal needs** — Renew demand once per season and distinguish it from demand already met.
- [ ] `07.3` **Clock controls** — Add pause, resume, step and speed controls backed by fixed simulation steps.
- [ ] `07.4` **Speed check** — Verify identical seasonal totals at different frame rates and after pausing.

### M08 · Editable terrain

Build a new valley and navigate it at different scales.

- [ ] `08.1` **Map dimensions** — Create a blank grid within supported limits and resolve neighboring cells.
- [ ] `08.2` **Terrain brush** — Paint land, hills, river and crossings with a preview of the affected cells.
- [ ] `08.3` **Map navigation** — Pan and zoom without losing track of the cell under the cursor.
- [ ] `08.4` **Placement checks** — Prevent edits that would strand a town on invalid terrain.

### M09 · Civilization setup

Start a world with a custom mix of neighbors.

- [ ] `09.1` **Civilization roster** — Create and name a civilization with a distinct map color and symbol.
- [ ] `09.2` **Starting towns** — Place, move or remove a founding settlement before the clock starts.
- [ ] `09.3` **Ownership overlay** — Show which settlements belong to each civilization and which land is open.
- [ ] `09.4` **Start validation** — Flag unassigned towns, duplicate names and missing starting quantities before play.

### M10 · Resource deposits

Give each resource a location, quantity and renewal rule.

- [ ] `10.1` **Deposit records** — Store the resource type and remaining amount separately from warehouse inventory.
- [ ] `10.2` **Input validation** — Accept an intentional zero and reject missing, negative or overflowing quantities.
- [ ] `10.3` **Extraction limits** — Prevent two crews from collecting more than one deposit contains.
- [ ] `10.4` **Recovery limits** — Restore renewable stock up to its local ceiling and leave exhausted ore depleted.

### M11 · Water and crops

Make upstream water use and soil fertility matter at harvest.

- [ ] `11.1` **River flow** — Route water downstream and flag disconnected or circular river courses.
- [ ] `11.2` **Irrigation** — Deduct farm withdrawals and report any unmet water demand.
- [ ] `11.3` **Field yield** — Calculate grain output from planted area, fertility and available irrigation.
- [ ] `11.4` **Dry spring check** — Compare downstream harvests before and after reducing the same spring’s flow.

### M12 · Timber, ore and fish

Let settlements gather materials and food beyond grain.

- [ ] `12.1` **Logging** — Move harvested timber from a forest to local stores and grow the forest back over time.
- [ ] `12.2` **Mining** — Extract a finite amount of ore each season and stop when the seam runs out.
- [ ] `12.3` **Fishing** — Limit the catch by fish stock and leave the remaining population to recover.
- [ ] `12.4` **Resource overlay** — Display remaining stock, recent extraction and expected recovery on the map.

### M13 · Resource editor

Change the landscape before play or during a paused season.

- [ ] `13.1` **Resource brush** — Place, move and remove deposits on compatible terrain.
- [ ] `13.2` **Property controls** — Edit spring flow, field fertility, deposit quantity and renewal rates with units.
- [ ] `13.3` **Change preview** — Show affected cells and before-and-after values before confirming a brush stroke.
- [ ] `13.4` **Dated changes** — Apply the confirmed edit once at the selected season and record its old value.
- [ ] `13.5` **Inventory check** — Remove a forest and verify that already stored timber remains available.

### M14 · Reusable starting worlds

Save an edited map and reopen it as a fresh scenario.

- [ ] `14.1` **Scenario format** — Version the starting map, seed, civilizations, resources and opening rules.
- [ ] `14.2` **Scenario files** — Read and write scenario data through the desktop layer in a player-selected folder.
- [ ] `14.3` **Import checks** — Reject unsupported versions, broken references and oversized worlds before replacing the open map.
- [ ] `14.4` **Scenario picker** — List saved worlds and verify that reopening one reproduces its starting conditions.

## People and livelihoods

### M15 · People and households

Follow individual residents and the families they live with.

- [ ] `15.1` **Resident records** — Track each person’s age, occupation, skills and household membership.
- [ ] `15.2` **Household records** — Connect people to one home settlement, a shared pantry and a budget.
- [ ] `15.3` **Founding population** — Generate the requested age and household mix from the world seed.
- [ ] `15.4` **Population setup** — Let players edit each town’s starting mix and retain it in saved scenarios.

### M16 · Jobs and skills

Match residents with local work and show where labor is scarce.

- [ ] `16.1` **Workplaces** — Give farms, mines, fisheries and logging camps a limited number of jobs.
- [ ] `16.2` **Job matching** — Assign eligible residents to vacancies using skills and a stable tie-breaker.
- [ ] `16.3` **Work experience** — Improve a practiced skill and make it useful in the next hiring round.
- [ ] `16.4` **Labor limits** — Scale resource output by staffed jobs and stop production at an empty workplace.

### M17 · Workshops and tools

Turn local materials into goods that other workers need.

- [ ] `17.1` **Sawmills** — Convert timber into planks and record the inputs consumed.
- [ ] `17.2` **Forges** — Turn ore and fuel into tools only when both are available.
- [ ] `17.3` **Tool use** — Let equipped crews work faster and account for worn-out equipment.
- [ ] `17.4` **Production report** — Show what a workplace made and which missing input limited output.

### M18 · Household food needs

Trace a town’s food shortage down to individual families.

- [ ] `18.1` **Food requirements** — Calculate seasonal needs from household membership and age groups.
- [ ] `18.2` **Pantry use** — Consume stored grain and fish before requesting more food.
- [ ] `18.3` **Local distribution** — Replace fixed town demand with household requests and reconcile distributed food.
- [ ] `18.4` **Unmet needs** — Track the size and duration of each household’s shortage across seasons.

### M19 · Births, aging and deaths

Let a settlement grow or shrink even when nobody moves.

- [ ] `19.1` **Age transitions** — Update ages at birthdays and apply the configured working-age boundaries.
- [ ] `19.2` **Births** — Add children to eligible households using the scenario’s birth settings.
- [ ] `19.3` **Mortality** — Use age and sustained deprivation to determine deaths and release occupied jobs.
- [ ] `19.4` **Household changes** — Allow adults to form a new household and reconcile belongings when a household ends.
- [ ] `19.5` **Population balance** — Check that births and deaths explain every change in a closed settlement.

### M20 · Population views

Explain how a town can keep its size while its workforce changes.

- [ ] `20.1` **Census totals** — Summarize age, occupation, skill and household size by town and civilization.
- [ ] `20.2` **Population filters** — Select a group in the census and list the people counted in it.
- [ ] `20.3` **Household inspector** — Show members, jobs, food needs and pantry balances for a selected home.
- [ ] `20.4` **Workforce check** — Compare Ironfell’s two 200-worker populations with 60 versus 20 growers.

## Government, markets and social policy

### M21 · Laws by civilization

Give neighboring governments different rules on the same map.

- [ ] `21.1` **Rule sets** — Store government, economic and social settings per civilization in the scenario.
- [ ] `21.2` **Policy editor** — Choose a civilization and preview a proposed change beside its current rule.
- [ ] `21.3` **Effective dates** — Apply a confirmed change to the selected civilization at the start of its scheduled season.
- [ ] `21.4` **Policy history** — Record who changed each rule, when it took effect and what it replaced.

### M22 · Government authority

Make the decision to release grain depend on who holds power.

- [ ] `22.1` **Government forms** — Assign decisions to an appointed governor, elected council or village assembly.
- [ ] `22.2` **Representation** — Apply voting rights to the electorate and fill council seats from election results.
- [ ] `22.3` **Proposals** — Track a request from submission through debate to a dated decision.
- [ ] `22.4` **Votes and vetoes** — Resolve approvals, ties and vetoes under the active government rules.
- [ ] `22.5` **Emergency release** — Show how an authorized exception can catch the last ferry while a delayed vote misses it.

### M23 · Property and harvesting rights

Determine who may work the land and keep its output.

- [ ] `23.1` **Ownership rules** — Let players choose family farms, common land or government workplaces for each site.
- [ ] `23.2` **Access checks** — Apply local rights to land, fisheries and mines before assigning workers.
- [ ] `23.3` **Output shares** — Divide harvested goods between owners and common stores without duplicating stock.
- [ ] `23.4` **Property view** — Show who controls a selected site and who receives its production.

### M24 · Wages and savings

Give households purchasing power that changes with employment.

- [ ] `24.1` **Money balances** — Set opening balances and transfer whole currency units between employers and households.
- [ ] `24.2` **Pay agreements** — Set a wage for each job and display it before a worker accepts.
- [ ] `24.3` **Payday** — Pay employed residents once per period and record any unpaid wages.
- [ ] `24.4` **Family accounts** — Show opening savings, wages received and the current balance in the household view.

### M25 · Local food markets

Let families buy food and see why some cannot afford it.

- [ ] `25.1` **Market offers** — Offer surplus food for sale while protecting reserves and existing commitments.
- [ ] `25.2` **Price rules** — Support a fixed price and a price that responds to local supply and demand.
- [ ] `25.3` **Purchases** — Move food to buyers and credit sellers in one transaction without spending the same funds twice.
- [ ] `25.4` **Market view** — Separate empty shelves from unaffordable prices when explaining unmet demand.

### M26 · Taxes and treasuries

Show where government revenue comes from and where it goes.

- [ ] `26.1` **Production tax** — Collect a configurable share of output and account for any rounding remainder.
- [ ] `26.2` **Public accounts** — Record money and goods separately in each civilization’s treasury.
- [ ] `26.3` **Spending limits** — Reserve available funds for approved services and flag unfunded requests.
- [ ] `26.4` **Budget panel** — Display receipts, spending, commitments and the remaining public balance.

### M27 · Relief and rationing

Compare who eats under different distribution rules.

- [ ] `27.1` **Relief eligibility** — Let players choose universal coverage or restrict relief by residency or employment.
- [ ] `27.2` **Ration shares** — Divide scarce food by household size or job priority with a consistent rule for ties.
- [ ] `27.3` **Relief delivery** — Move public grain to eligible households after purchases and update unmet needs.
- [ ] `27.4` **Mara’s winter** — Distribute the same 20 sacks under both policies and show which families gained or lost.

### M28 · Housing and residency

Limit settlement growth by available homes and the right to occupy them.

- [ ] `28.1` **Housing supply** — Assign starting homes and track vacancies and capacity separately from population.
- [ ] `28.2` **Residency rules** — Apply settlement permits and employer-provided housing to applicants.
- [ ] `28.3` **Housing assignments** — Allocate vacancies once and preserve the waiting list for the next season.
- [ ] `28.4` **Housing panel** — Show available homes, waiting households and reasons an application failed.

### M29 · Education and apprenticeships

Give residents a path into skilled work.

- [ ] `29.1` **Training places** — Fund a limited number of apprenticeships from the public budget.
- [ ] `29.2` **Admissions** — Apply age, skill and residency requirements to applicants.
- [ ] `29.3` **Graduation** — Turn completed training into a skill that qualifies a resident for a new job.
- [ ] `29.4` **School report** — Show enrollment, graduates and applicants turned away for lack of funding.

## Travel and trade

### M30 · Routes between towns

Find a usable journey by road or ferry.

- [ ] `30.1` **Transport links** — Let players connect towns by road or ferry and set travel time, capacity and seasonal availability.
- [ ] `30.2` **Route search** — Choose a reachable path with a consistent result when two paths cost the same.
- [ ] `30.3` **Route updates** — Recalculate affected journeys after a road, river crossing or destination changes.
- [ ] `30.4` **Route overlay** — Draw the chosen path and identify any link blocking the journey.

### M31 · Shared ferry capacity

Resolve competing requests for the same crossing fairly and repeatably.

- [ ] `31.1` **Booking requests** — Collect each town’s requested cargo space before assigning any places.
- [ ] `31.2` **Space allocation** — Let players set a priority rule and use it to divide seats or cargo space among requests.
- [ ] `31.3` **Season reset** — Release expired bookings and reopen capacity for the next departure.
- [ ] `31.4` **Crowded ferry check** — Submit two requests for 20 spaces in both orders and allocate at most 30 in total.

### M32 · Trade agreements

Let Ironfell exchange forged tools for Reedbank grain.

- [ ] `32.1` **Import needs** — Calculate shortages after local production, household demand and protected reserves.
- [ ] `32.2` **Export offers** — Quote surplus quantities and the goods or money requested in return.
- [ ] `32.3` **Deal matching** — Accept only compatible offers with available stock and a usable route.
- [ ] `32.4` **Trade commitments** — Set aside both sides’ payment and goods until dispatch or cancellation.

### M33 · Cargo in transit

Follow a shipment from the loading dock to the receiving market.

- [ ] `33.1` **Dispatch** — Load committed goods within the allocated capacity and debit their source once.
- [ ] `33.2` **Travel progress** — Advance cargo along its route and hold it safely if a crossing closes.
- [ ] `33.3` **Arrival** — Deliver the goods and settle the agreed payment exactly once.
- [ ] `33.4` **Shipment inspector** — Show the origin, destination, cargo, expected arrival and reason for any delay.

### M34 · Tolls and duties

Make the cost of a crossing affect trade and the port’s budget.

- [ ] `34.1` **Ferry fares** — Quote a toll based on cargo and the port’s current rules.
- [ ] `34.2` **Import duties** — Apply the destination’s duty to the quoted cost before a deal is accepted.
- [ ] `34.3` **Fee settlement** — Credit the correct treasury for each completed crossing and import.
- [ ] `34.4` **Crosswater’s schools** — Verify that fewer paid crossings can reduce funded apprenticeships next season.

### M35 · Independent trading decisions

Let neighbors adapt when a supplier fails or a route gets expensive.

- [ ] `35.1` **Supplier comparison** — Rank available offers by delivered cost, arrival time and usable quantity.
- [ ] `35.2` **Fallback choices** — Try another reachable seller when a preferred deal fails.
- [ ] `35.3` **Seasonal purchasing** — Let each civilization submit its own orders from the same opening world.
- [ ] `35.4` **Trade explanation** — Show the winning offer and why cheaper or closer alternatives were rejected.

## Migration and expansion

### M36 · Household decisions

Explain why one family leaves a struggling town while another stays.

- [ ] `36.1` **Reasons to move** — Track shortages, unemployment and housing pressure for each household.
- [ ] `36.2` **Destination comparison** — Compare reachable towns by food access, job openings, housing and moving costs.
- [ ] `36.3` **Freedom of movement** — Check exit restrictions and destination residency rules before proposing a move.
- [ ] `36.4` **Decision summary** — Show the strongest reason to stay, leave or rule out a destination.

### M37 · Moving between towns

Relocate a family without losing residents, savings or possessions.

- [ ] `37.1` **Move reservations** — Reserve a suitable home and travel space before releasing the old home.
- [ ] `37.2` **Household transfer** — Move members and possessions together and close old job assignments.
- [ ] `37.3` **Failed relocation** — Release reservations and restore the original state when a move cannot finish.
- [ ] `37.4` **Migration balance** — Verify that moving four people changes the two town totals by four and the world total by zero.

### M38 · Construction

Turn spare timber, tools and labor into usable buildings.

- [ ] `38.1` **Project plans** — Choose a site and show the material cost and labor required to build a home.
- [ ] `38.2` **Material delivery** — Commit local supplies or request missing materials through existing trade routes.
- [ ] `38.3` **Building work** — Advance construction only when workers and the required supplies are present.
- [ ] `38.4` **Completion** — Add housing capacity once and account for materials when work is canceled.

### M39 · A camp at South Ford

Allow a civilization to found its first settlement beyond its capital.

- [ ] `39.1` **Site comparison** — Rank open sites by water, timber, food access and travel distance.
- [ ] `39.2` **Founding permission** — Submit the preferred site to the authority responsible for expansion.
- [ ] `39.3` **Founding crew** — Send workers and supplies to an approved site and create a camp on arrival.
- [ ] `39.4` **Camp inspection** — Show who founded the camp, what sustains it and what it still lacks.

### M40 · Settlement growth and decline

Let a camp become a permanent town or disappear from the map.

- [ ] `40.1` **Winter survival** — Promote a camp to a village when families can remain through winter.
- [ ] `40.2` **Town growth** — Recognize a town when sustained employment and trade meet its growth rules.
- [ ] `40.3` **Decline** — Record lost status after prolonged job losses and mark an empty settlement abandoned.
- [ ] `40.4` **Resettlement** — Reopen an abandoned site without duplicating buildings or erasing its history.

### M41 · Territorial control

Distinguish the land a government claims from the land it can supply.

- [ ] `41.1` **Land claims** — Record claims independently of where people live and work.
- [ ] `41.2` **Administrative reach** — Use supply routes to determine which claimed regions a government can serve.
- [ ] `41.3` **Disputed regions** — Preserve competing claims until the governments reach a settlement.
- [ ] `41.4` **Political map** — Draw claimed, governed and contested land as separate overlays.

## Diplomacy and conflict

### M42 · Relations between neighbors

Show how past dealings affect the next negotiation.

- [ ] `42.1` **Diplomatic records** — Track each government’s view of its neighbors separately.
- [ ] `42.2` **Trust changes** — Record how delivered aid, broken agreements and disputed land affect trust.
- [ ] `42.3` **Relations panel** — Show recent incidents alongside active obligations for a selected pair.

### M43 · Passage rights and relief

Let two civilizations negotiate access or emergency supplies.

- [ ] `43.1` **Diplomatic offers** — Propose a dated right of passage or a specific quantity of emergency grain.
- [ ] `43.2` **Government response** — Route acceptance, refusal or delay through the receiving government’s decision rules.
- [ ] `43.3` **Agreement effects** — Open the agreed route or authorize the relief shipment after both sides consent.
- [ ] `43.4` **Expiration** — End temporary rights on schedule and record fulfilled or broken obligations.

### M44 · A shared bridge

Give neighbors a way to cooperate even when their interests differ.

- [ ] `44.1` **Joint funding** — Record separate pledges toward a crossing and prevent overspending.
- [ ] `44.2` **Bridge construction** — Use committed materials and labor to connect the banks at South Ford.
- [ ] `44.3` **Road opening** — Offer the completed crossing as an alternative to Crosswater’s ferry.
- [ ] `44.4` **Bypass comparison** — Compare travel time, toll income and trade volume before and after opening the bridge.

### M45 · A contested crossing

Follow the civilian consequences of a dispute over South Ford.

- [ ] `45.1` **Border dispute** — Let either claimant request shared access or exclusive control.
- [ ] `45.2` **Blockade** — Restrict passage for affected traffic while preserving cargo already in transit.
- [ ] `45.3` **Displacement** — Pass interrupted supplies and lost work into existing household decisions.
- [ ] `45.4` **Settlement terms** — Reopen the crossing under negotiated terms and reconcile paused shipments.

### M46 · Autonomous government responses

Watch different governments respond to the same crisis without player orders.

- [ ] `46.1` **Public priorities** — Rank food security, housing and revenue needs using each government’s priorities.
- [ ] `46.2` **Policy proposals** — Turn the most urgent shortage into an eligible relief, trade or residency proposal.
- [ ] `46.3` **Review period** — Wait for a decision and measure its effect before repeating the same proposal.
- [ ] `46.4` **Decision history** — Explain which need prompted action, who approved it and why alternatives lost.

## History, saves and comparisons

### M47 · Town and civilization summaries

Move from a change on the world map to the places and people behind it.

- [ ] `47.1` **Map layers** — Switch between population, resources, trade and political control without moving the camera.
- [ ] `47.2` **Town overview** — Show the selected town’s food supply, job vacancies, homes and recent arrivals together.
- [ ] `47.3` **Civilization overview** — Compare active laws, public spending and production across neighboring governments.
- [ ] `47.4` **Detail links** — Open the matching household, shipment or law from a summary row at the same simulation date.

### M48 · A searchable world history

Find the decisions behind a shortage, a migration or a new border.

- [ ] `48.1` **Event index** — Organize the season history by location, participant and date for fast lookup.
- [ ] `48.2` **Cause links** — Connect an outcome to the relevant rule, resource edit or shipment.
- [ ] `48.3` **Timeline filters** — Filter the event list by date, place, civilization or household.
- [ ] `48.4` **Jump to an event** — Select a timeline entry to center the map on its location and open the related records.

### M49 · A history for each family

Follow the same people through changes in work, residence and policy.

- [ ] `49.1` **Life events** — Record births, training, job changes, deaths and moves against stable resident IDs.
- [ ] `49.2` **Household timeline** — Group changes to income, housing and relief around the affected family.
- [ ] `49.3` **Historical census** — Keep seasonal population summaries even after a family’s home settlement is abandoned.
- [ ] `49.4` **Follow a resident** — Keep a chosen resident selected across moves and preserve their history after death.

### M50 · Saving a live world

Capture the state of a running valley at the end of a season.

- [ ] `50.1` **Save header** — Record the format version, simulation date, random generator state and starting scenario.
- [ ] `50.2` **Map records** — Save and restore terrain, resource balances, buildings, ownership and routes.
- [ ] `50.3` **Population records** — Preserve residents, household membership, occupations and housing assignments.
- [ ] `50.4` **Economic records** — Restore inventories, reserves, accounts and outstanding payments without duplicating goods.

### M51 · Resuming unfinished business

Resume a season with every outstanding decision and shipment intact.

- [ ] `51.1` **Pending decisions** — Restore the active laws, future commands, proposals and votes in their original order.
- [ ] `51.2` **Unfinished journeys** — Preserve travelers, cargo, travel progress, reserved space and payment obligations.
- [ ] `51.3` **Projects and agreements** — Carry remaining construction work, funding pledges and treaty terms into a restored world.
- [ ] `51.4` **History records** — Reconnect timeline events and their causes to the correct towns and households.
- [ ] `51.5` **Resume check** — Compare the next season of a restored world with an uninterrupted run.

### M52 · Safe loading and recovery

Protect a working world if a save is interrupted or incompatible.

- [ ] `52.1` **Save slots** — List local saves with scenario name, date and format version.
- [ ] `52.2` **Safe writes** — Finish and validate a temporary save before replacing the previous copy.
- [ ] `52.3` **Load validation** — Reject corrupt data, broken references and unsupported versions before changing the live world.
- [ ] `52.4` **Autosave recovery** — Keep a recent completed season available after a failed save or interrupted session.

### M53 · Rewind and replay

Return to an earlier season and reproduce what happened next.

- [ ] `53.1` **Command history** — Store player inputs in their original order with the simulation version and seed.
- [ ] `53.2` **Checkpoints** — Keep a bounded set of recent world snapshots and identify the earliest available date.
- [ ] `53.3` **Replay controls** — Restore a checkpoint and replay commands up to a selected season.
- [ ] `53.4` **Divergence check** — Detect the first mismatched season and report it instead of showing an unreliable replay.

### M54 · Two futures side by side

Change one decision and compare the results on the same date.

- [ ] `54.1` **Alternate run** — Copy a checkpoint without changing the original run or its future commands.
- [ ] `54.2` **Matched dates** — Advance both runs to the same season and flag incompatible starting conditions.
- [ ] `54.3` **Comparison charts** — Show differences in population, reserves, migration and trade over time.
- [ ] `54.4` **Winter comparison** — Trace the jump from 10 to 20 delivered sacks to Reedbank’s reserve release.

## Playtesting and desktop release

### M55 · A guided first game

Help a new player investigate Ironfell’s missing grain.

- [ ] `55.1` **Scenario selection** — Offer the guided Alder Valley winter alongside a blank custom world.
- [ ] `55.2` **First shipment guide** — Walk through selecting Ironfell, advancing time and reading the ferry manifest.
- [ ] `55.3` **First policy experiment** — Guide the player through releasing the reserve and comparing the two winters.
- [ ] `55.4` **Restart and exit** — Let players skip the guide, repeat a step or return to free play.

### M56 · Readable desktop controls

Keep the map and inspectors usable across screen sizes and input methods.

- [ ] `56.1` **Keyboard navigation** — Reach clock controls, map selection and open panels without a mouse.
- [ ] `56.2` **Display scaling** — Scale labels and panels without clipping values or hiding confirmation buttons.
- [ ] `56.3` **Map symbols** — Pair colors with symbols and patterns for ownership, shortages and disputed borders.
- [ ] `56.4` **Selection consistency** — Retain the same date and selected place when switching between views.

### M57 · Long-running worlds

Catch errors that only emerge after many seasons of play.

- [ ] `57.1` **Repeatable scenarios** — Collect small seeded worlds covering drought, abundance, migration and isolation.
- [ ] `57.2` **Balance checks** — Reconcile people, stored goods, cargo and treasury transfers after every simulated season.
- [ ] `57.3` **Capacity limits** — Exercise full population, history and command buffers and verify explicit error handling.
- [ ] `57.4` **Extended runs** — Run the scenarios for many generations and report the first failed season and seed.

### M58 · Simulation calibration

Check that changing a rule produces understandable tradeoffs across different worlds.

- [ ] `58.1` **Baseline results** — Record population, shortages, settlement survival and trade for the scenario collection.
- [ ] `58.2` **Controlled changes** — Vary one resource or policy at a time while holding the starting world fixed.
- [ ] `58.3` **Outcome review** — Flag changed outcomes across the full collection and explain the differences before accepting new baselines.

### M59 · Performance at scale

Keep the map responsive as settlements and trade routes multiply.

- [ ] `59.1` **Workload measurements** — Measure simulation time, rendering time and memory separately on fixed world sizes.
- [ ] `59.2` **Map visibility** — Skip offscreen drawing and verify that visible map features stay unchanged.
- [ ] `59.3` **Fast-forward limits** — Bound work per displayed frame while preserving every simulation step.
- [ ] `59.4` **Performance checks** — Compare measured runs with documented budgets and verify that final world states still match.

### M60 · Windows release

Launch, play and resume the game from a clean local installation.

- [ ] `60.1` **Release package** — Bundle the optimized executable, required SDL3 runtime, assets and starter scenarios.
- [ ] `60.2` **User data folders** — Keep saves and preferences writable outside the installed game directory.
- [ ] `60.3` **Packaged game check** — Start the packaged game on a clean test system, play a winter, save and reload.
- [ ] `60.4` **Player quick start** — Document launch steps, controls, save locations and recovery from common startup failures.
- [ ] `60.5` **Release candidate** — Run the final checks and assemble a versioned archive with release notes.
