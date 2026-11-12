# 12. Company finance

Status: draft 1. M2 needs cash, affordability, the cost categories and the tier factors for
Cozy and Sandbox (4.1 to 4.4). Loans, upkeep, company value and bankruptcy are M3.

## 1. Purpose

The company's money: where it comes from, where it goes, what can be borrowed, and what
happens when it runs out. For the player it is the scoreboard and the brake. The plan's
difficulty tiers are mostly defined here. It serves **growing the business**.

## 2. How OpenTTD does it

Sources read: `src/economy.cpp` (`CompaniesPayInterest`, `CompaniesGenStatistics`,
`CompanyCheckBankrupt`, `CalculateCompanyValue`, `CalculateCompanyAssetValue`,
`UpdateCompanyRatingAndValue`, `RecomputePrices`), `src/company_cmd.cpp`
(`SubtractMoneyFromCompany`, `CheckCompanyHasMoney`, `GetAvailableMoney`),
`src/misc_cmd.cpp` (`CmdIncreaseLoan`, `CmdDecreaseLoan`), `src/economy_type.h` (the
expense categories), `src/rail.h` and `src/station_cmd.cpp` for maintenance.

**Money and loan.** A company has a cash balance and a loan. It starts with the maximum
loan drawn, so its opening cash is borrowed. The player can borrow up to the maximum and
repay, in fixed steps. The maximum is a difficulty setting scaled by inflation. Interest
is charged monthly at a yearly rate from the difficulty settings; the monthly amounts are
computed so that twelve of them add up exactly to the yearly figure. A negative cash
balance is charged interest too, so that not borrowing is no way round it.

**Paying.** Every command returns a cost with a category. A command is refused if the
company cannot pay, with the amount needed in the message. Periodic costs (running costs,
interest, maintenance) are simply subtracted and can drive cash negative.

**Categories.** Each money movement is booked to one of about a dozen lines: construction,
new vehicles, running costs per vehicle type, property maintenance, income per vehicle
type, loan interest, other. The finance window shows three years of these lines side by
side. A separate set of quarterly figures (income, expenses, cargo delivered, a
performance score, company value) feeds the graphs, kept for six years.

**Prices.** Every price is a base price multiplied by a difficulty factor for its group
(construction costs and running costs each have three levels) and by the price inflation
index (spec 07).

**Maintenance.** Stations cost a small monthly amount per facility. Optionally, track, road,
canals, signals and airports have a monthly maintenance cost which, per kind, grows a
little faster than the amount owned (the count is multiplied by a term that rises with its
square root).

**Company value.** Asset value (a fixed amount per station facility plus one and a half
times the current value of every vehicle) plus cash minus loan. A performance score out of
1,000 is assembled from nine capped components: number of vehicles, number of stations,
lowest vehicle profit, lowest and highest quarterly income, cargo delivered, cargo
variety, cash, and loan.

**Bankruptcy.** Each month a company whose cash, counting the unused part of its loan, is
below zero advances a counter; otherwise the counter resets. At about three months the
newspaper reports the company in trouble. At about six it is offered for sale to the
others at its asset value. At about nine it is closed down and its property removed. A
lone human player is never removed: the game goes on with the debt. Companies can also be
bought outright when a setting allows.

**Quirks.**

- Starting in debt confuses newcomers; the first advice they get is "repay the loan when
  you can", by hand, in steps.
- Running out of money stops all building with an error message and no guidance.
- The finance window is a table of numbers with no indication of which line or vehicle is
  responsible.
- The performance score rewards having many vehicles and stations whatever they earn.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| Cash, a loan with a limit and interest, costs booked to categories, yearly statements | It is a business game. |
| Commands refused when unaffordable, with the amount | Clear. |
| Station and track upkeep | Unused track should cost something on the tiers that want tight money. |
| A company value from cash, debt and assets | Needed for rivals, takeovers and the end-of-game summary. |
| A bankruptcy sequence with warnings | Plan difficulty table. |

| Change | Why |
|---|---|
| The company starts with its own cash and no debt | "You begin by owing the bank" is a needless first puzzle. The loan is there when wanted. |
| Borrowing is offered at the moment it is needed, and can repay itself | "Not enough money" always comes with "Borrow ¤x" when that is possible. |
| The loan limit grows with the company | A larger company can finance larger projects; the late game does not outgrow a fixed limit. |
| Upkeep is linear | Predictable. The square-root term exists to curb sprawl on huge multiplayer maps. |
| Each tier has its own answer to running out of money, from "the bank covers it" to a quick end | Plan difficulty table. |
| The statement can be opened by line: every figure can be traced to lines and vehicles | "Why?" on everything. |
| No performance score for now | It rewards the wrong things. Goals and milestones (a later spec) replace it for single play; M5 needs a league measure and should design one then. |

## 4. Our design

### 4.1 Money and affordability

Per company: `cash` and `loan` (64-bit ¤), the options `auto_borrow` and `auto_repay`, the
distress counters of 4.8, and the statements of 4.5.

```
credit    = loan_limit - loan                         (4.3)
available = cash + (auto_borrow ? credit : 0)
```

A command with a positive cost is accepted only if `cost <= available`. If `cost > cash`,
the command first borrows the smallest number of whole loan steps that covers the
difference. A refusal carries `cannot_afford` with the cost, `available`, and how much
could be borrowed by hand.

Periodic charges (4.6) are always applied and may make `cash` negative.

On Sandbox every cost is computed, shown and booked as zero.

### 4.2 Tier factors

All prices: `base x factor x cost_index`, rounded to the nearest ¤, at least ¤1 unless the
factor is 0. All cargo income: the result of spec 07 4.1 times the income factor.

| | Sandbox | Cozy | Easy | Medium | Hard | Godlike |
|---|---|---|---|---|---|---|
| Plan label | unlimited | generous, no interest | comfortable | standard | tight | brutal |
| Starting cash | none needed | ¤300,000 | ¤200,000 | ¤120,000 | ¤80,000 | ¤50,000 |
| Construction and vehicle price factor ‰ | 0 | 750 | 900 | 1000 | 1150 | 1300 |
| Running-cost factor ‰ | 0 | 750 | 900 | 1000 | 1150 | 1300 |
| Upkeep factor ‰ | 0 | 0 | 500 | 1000 | 1250 | 1500 |
| Income factor ‰ | 1000 | 1150 | 1050 | 1000 | 950 | 900 |
| `LOAN_BASE` | | ¤200,000 | ¤250,000 | ¤250,000 | ¤200,000 | ¤150,000 |
| `LOAN_ASSET_SHARE` ‰ | | 500 | 500 | 400 | 300 | 200 |
| Interest ‰ per economy year | | 0 | 20 | 40 | 60 | 90 |
| `auto_borrow`, `auto_repay` default | | on | on | off | off | off |

Sizing: the first line of M2 (about 150 tiles of track, two small stations, a depot and one
train) costs roughly ¤45,000 at base prices, so Cozy starts with room for five or six such
lines and Godlike with one.

### 4.3 The loan

```
loan_limit = max(LOAN_BASE * cost_index, assets * LOAN_ASSET_SHARE / 1000)
             rounded down to a whole number of loan steps
loan step  = ¤10,000 * cost_index, rounded to the nearest ¤1,000
```

`assets` is the asset part of the company value (4.7), as of the last monthly update.

- `Borrow(steps)`: refused beyond the limit.
- `Repay(steps)`: refused beyond `cash` or beyond the loan.
- If the limit falls below the loan (assets shrank), nothing is called in; the company
  simply cannot borrow until it is back under.
- **Auto-repay**: at the start of each economy month, if `cash - one step >=
  REPAY_RESERVE` (¤20,000 x `cost_index`) and `loan > 0`, repay one step. One step a month
  at most.

**Interest** at the start of each economy month:

```
interest_acc += loan * rate + max(0, -cash) * 2 * rate          per mille per year
charge        = interest_acc / 12,000;  interest_acc = interest_acc mod 12,000
```

An overdraft (negative cash) is charged at twice the rate. On Cozy the rate is 0.

### 4.4 Categories

Every movement of money is booked to exactly one category:

| Category | Contains |
|---|---|
| Income, rail | Cargo income of trains (spec 07), including subsidy multipliers |
| Income, road | The same for road vehicles |
| Construction | Terraforming, clearing, track, signals, stations, depots, bridges, tunnels, roads; salvage and undo refunds as negative amounts |
| Vehicles | Purchases, refits, renewals and replacements; sales as negative amounts |
| Running, rail | Monthly running costs of trains (spec 10 4.4) |
| Running, road | The same for road vehicles |
| Upkeep | 4.6 |
| Interest | 4.3 |
| Towns and other | Town actions, house purchases, recall fees, industry funding |

Each booked amount also carries, where it applies, the line and the vehicle, so that any
figure can be broken down.

### 4.5 Statements

The books run on economy time: a **financial year** is 12 economy months. With the default
calendar it coincides with the calendar year; otherwise the statement is headed with the
calendar date on which it closed.

Kept per company: the current and the last three financial years by category; and per
economy month, for the last 72 months: income, expenses, cargo delivered, company value.
At each year end the Gazette prints the annual report and the alert bar offers the
statement.

### 4.6 Upkeep

At the start of each economy month the company pays one twelfth (remainder carried) of the
yearly upkeep of everything it owns, at base prices times the upkeep factor and
`cost_index`:

| Item | Per economy year |
|---|---|
| Track piece | ¤4 (x the rail kind's upkeep factor) |
| Turnout, diamond, level crossing | + ¤10 each |
| Deck piece, bore piece | + ¤20, + ¤25 |
| Signal | ¤6 |
| Platform tile | ¤20 |
| Station building, small / medium / large; goods shed | ¤60 / ¤150 / ¤400; ¤100 |
| Depot | ¤150 |
| Road and road stops | spec 14 |

Counts are kept up to date by the build and remove commands, so the monthly charge is a
multiplication.

### 4.7 Company value

Updated at the start of each economy month:

```
assets = sum of vehicle values (spec 10 4.6)
       + 400 per mille of the current price of rebuilding the company's track pieces,
         signals, station parts, depots, decks and bores (structure only: no earthworks,
         no clearing)
value  = assets + cash - loan
```

### 4.8 Running out of money

A company is **in distress** at the start of an economy month if `cash < 0` and it has no
credit left. `distress_months` counts consecutive months in distress; it is reset to 0
after three consecutive months out of distress.

While `cash < 0` the company cannot issue commands with a positive cost, except `Repay`,
selling, and removal that pays salvage. (On Cozy this alone is the whole consequence.)

| Tier | Plan label | What happens |
|---|---|---|
| Sandbox | none | There is no money. |
| Cozy | none | The bank covers any shortfall without interest and without limit. A banker's note explains, once, that new purchases resume when the balance is positive. No counter runs. |
| Easy | bailout | At 6 months: the bank **restructures**. The overdraft is added to the loan even beyond the limit, cash becomes 0, and the part of the loan above the limit is interest-free for 3 economy years. Gazette item. The counter resets. This can repeat. |
| Medium | yes, slow | At 6 months: warning (Gazette, standing alert with 4.9's analysis). At 18: final notice. At 24: bankrupt. |
| Hard | yes | Warning at 3, final notice at 9, bankrupt at 12. |
| Godlike | yes, fast | Warning at 2, final notice at 4, bankrupt at 6. |

**Bankrupt** in single play: the simulation stops accepting that company's commands and
raises the end event. The game offers: go back to the autosave from the start of the
warning; continue this world as a Sandbox; or the summary screen. With rivals (M5) the
company is offered for sale at its asset value for three economy months and then wound up:
vehicles sold, track and stations removed over the following months.

### 4.9 "Why?" sentences

| Code | Sentence | One-click fix |
|---|---|---|
| `cannot_afford` | "This costs ¤{n}. You have ¤{m}." | "Borrow ¤{k} and build" when credit allows; otherwise "Show what is losing money". |
| `overdrawn` | "The company is ¤{n} overdrawn, so nothing new can be bought." | "Borrow ¤{k}" / "Show what is losing money". |
| `losing_money` | "The company lost ¤{n} over the last 12 months." With the largest causes, from the booked amounts: "{Line} loses ¤{a} a year" (spec 11) / "Interest takes ¤{b} a year, {x} % of income" / "Upkeep of {k} pieces of track nothing has used this year costs ¤{c}". | "Open {line}" / "Repay ¤{k}" / "Show unused track". |
| `distress_warning` | "The bank is worried. At this rate the company has {n} months." | The same list. |
| `restructured` (Easy) | "The bank has turned your overdraft into a loan. No interest is due on ¤{n} of it until {date}." | none |
| `loan_limit` | "The bank lends up to ¤{n} against a company of this size." | none |

The simulation supports these with two queries: profit by line for the last 12 economy
months, and the track pieces of the company that no train has occupied for 12 economy
months (a per-piece "last used" month, updated when a piece is released, spec 04).

### 4.10 Constants

Besides the table in 4.2: `REPAY_RESERVE` ¤20,000; upkeep prices of 4.6; the 400 ‰ book
share of 4.7; distress months of 4.8.

## 5. Test cases

1. **Affordability.** Medium, cash ¤5,000, loan ¤0, limit ¤250,000, `auto_borrow` off: a
   ¤12,000 purchase is refused with `cannot_afford` (available ¤5,000, could borrow
   ¤250,000). With `auto_borrow` on it succeeds, the loan becomes ¤10,000 and cash ¤3,000.
2. **Price rounding.** A ¤71 diagonal piece on Cozy with index 1.0 costs ¤53; on Godlike
   ¤92; on Sandbox ¤0.
3. **Interest sums exactly.** Medium, loan ¤100,000 held for 12 economy months: the twelve
   charges add up to ¤4,000 exactly.
4. **Overdraft interest.** Medium, loan at the limit and cash -¤10,000 for a month: that
   month's interest includes ¤10,000 x 80 / 12,000 = ¤66 for the overdraft (with the
   remainder carried).
5. **Auto-repay.** Easy, cash ¤95,000, loan ¤30,000: at the next three month starts one
   step is repaid each time while cash minus the step stays at or above ¤20,000.
6. **Loan limit grows.** Medium: assets of ¤1,000,000 give a limit of ¤400,000.
7. **Upkeep.** Medium, index 1.0: 1,200 plain track pieces, 40 signals, 30 platform tiles
   and one depot cost 4,800 + 240 + 600 + 150 = ¤5,790 a year, ¤482 a month with the
   remainder carried so that twelve months total ¤5,790. On Cozy ¤0.
8. **Categories add up.** Over any period, the change in cash equals the sum of all
   category totals plus loans drawn minus loans repaid.
9. **Cozy never ends.** A Cozy company run at a loss for 50 economy years is never
   bankrupt, pays no interest, and can buy again in the first tick its cash is positive.
10. **Easy restructuring.** Six consecutive months in distress with cash -¤40,000: cash
    becomes 0, the loan rises by ¤40,000 above its limit, the excess is interest-free for
    36 economy months, the counter is 0.
11. **Medium timeline.** Distress from month 0: warning event at month 6, final notice at
    18, end event at 24. Two months out of distress at month 10 do not reset the counter;
    three do.
12. **Negative cash blocks buying, not selling.** With cash -¤1, `BuyTrain` is refused with
    `overdrawn`; `Sell` and `RemoveTrack` succeed and credit their proceeds.
13. **Company value.** A company with ¤50,000 cash, a ¤20,000 loan, vehicles worth ¤60,000
    and structures whose rebuilding price is ¤200,000 is worth ¤170,000.

## 6. Open questions

1. **All starting numbers** are placeholders for the balance simulation: the bot company
   should show each tier "winnable and not boring" (plan 5.1).
2. **Should Cozy have a loan at all?** With the bank silently covering shortfalls it is
   redundant. It is kept so that the screens are the same on every tier; it could be
   hidden.
3. **What ends a Medium game.** A hard stop after 24 months of distress is the classic answer. A
   softer one (the bank takes over and sells the worst lines) keeps the world alive.
4. **Upkeep on unused track** is the main reason to tidy up. If it turns out to feel like
   a tax on beauty (decorative sidings, spare loops), it should apply only above some
   allowance.
5. **A league measure for rivals** and takeovers are M5.
6. **Financial year versus calendar year** differ when the calendar pace is not the
   default. The statement uses economy years. If that confuses, the calendar pace setting
   should be offered only at game start and described as "how long an era lasts".
