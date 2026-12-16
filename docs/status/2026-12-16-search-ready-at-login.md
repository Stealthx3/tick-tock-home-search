# A login's first search does not wait (2026-12-16, branch `search-ready-at-login`)

The first letter typed after a login waited for all of KRunner's plugins.

- **`SearchController::prepare()`** makes KRunner's model, which loads its plugins at once. `tick-tock-home` calls it 2 s after the start, once the pie's warm-up is over and while no pie is open (`loadSearch()`, "the search is ready in … ms" in the log).
- **All but KDE's unit converter.** When it loads it asks the European Central Bank for currency rates, if the saved ones are more than a day old, and loads every TLS certificate for that. It comes with the first search that has a number and more than a sum ("5 k", not "5" or "5+6"), without which there is nothing to convert. So nothing goes out at login, and nothing at all for someone who never converts. Before, the request went out at a login's first search.
- KRunner's own settings still count: its list of allowed plugins only narrows (`RunnerManager::setAllowedRunners`).
- **"5 usd in eur" as the very first search** had no answer until another key was pressed, when no rates were saved or old ones, in KRunner too: the converter knows "usd" only once the new rates are there, and is not asked again. It is now asked again, up to four times, 0.6 s apart, until there is an answer.

**Measured** on the Dell (Intel GPU, 3440x1440 at 1.25, 120 Hz, no rates saved, medians of three, twice):

| | before | after |
|---|---|---|
| A login's first letter, until its first frame | 205 and 216 ms | 28 and 19 ms |
| At login, nobody waiting | nothing | 63 to 113 ms |
| The first conversion's unit letter | (in the first letter) | 68 to 77 ms, after the search has opened |
| Memory before any search | 70 to 87 MB | 80 to 90 MB, the same as before after the first search |

**Tests:** `e2e.first-search` (new): the plugins are there before any search and the converter is not, an app and a sum leave it out, "3 km in miles" and "5 usd in eur" answer as the very first search, typed and handed over whole. It passes with the converter installed, and without it, as in the CI images, where that is said. By hand, with the real network: "5 usd in eur" first, with no rates and with three days old ones, answers 0.8 s after the last key.

## Open points

- A KRunner plugin installed and switched on during a session is found by the overlay only after the first conversion or the next login.
- With KRunner's hidden `loadAll` state the list does not count, and the converter loads at login after all.
- Seen in both versions: a second search that begins with "c" holds the program for about 90 ms. To be looked at.
