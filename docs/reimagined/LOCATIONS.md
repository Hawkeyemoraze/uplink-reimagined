# Starting-location bonuses

Code: `uplink/src/reimagined/location/`. Data: `data/locbonus/*.json` (later layers replace a city by name,
`"remove": true` deletes it). Nothing is saved: the city is read from the gateway's map position.

Each gateway city gives a +10% pay bonus on contracts whose employer matches (industry id or company type),
plus one small perk. Rules in one city do not stack with each other; the city bonus stacks with the
starting background and the difficulty preset. The bonus is shown in a box under the map screen for the city the mouse is on (the bottom tooltip line also has it, but the ZephyrOS dock covers that line). Smoke mode `startscreen` takes the `gateway-perks` screenshot.

| City | Pay +10% on | Perk |
|---|---|---|
| Moscow | Western strategic firms (bigtech, chips, banking, oil, defence, aerospace, social, telecom, ecommerce, ev, ailab, streaming) | traces 8% slower (`trace_speed` x0.92) |
| Los Angeles | tech: bigtech, chips, social, ailab, analytics, streaming | software 5% cheaper |
| New York | banking, crypto, financial companies | laundering fee -10% |
| Chicago | logistics: ecommerce, gig, food, ev | heat cools 10% faster |
| London | government | rating gains +5% |
| Tokyo | chips, bigtech, ev, ailab | hardware 5% cheaper |
| Hong Kong | ecommerce, crypto, food, gig | fines -5% |
| Sydney | oil, food, industrial companies | heat cools 10% faster |

Stat keys: any difficulty knob (read through `RiDiff`) plus `shop_software`, `shop_hardware`, `launder_fee`.
