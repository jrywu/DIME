# #206 the base scores of the Array and phonetic tables come from the language model

## Reproduction

Open `lime.db` in LIME, and type a code that has the characters of several longer codes.

## Cause

The base score was the row number, counted from the end of the table.

## Correction

`scripts/add_input_tables.py` gives the three tables the values of the language model when the database is built. The table versions change, so DIME replaces these tables in an installed `lime.db`. `Tables/` has the same two tables for LIME.

## Tests

The complete DIME 2.0 branch with this change passed 537 tests without windows. This change was not built alone.

`scripts/test_table_scores.py` checks the tables, the lists, the upgrade and a backup in LIME. `scripts/test_cangjie_codes.py` checks the Cangjie table.

## Open checks

1. Build this branch alone, and run its tests.
2. Upgrade an installed `lime.db`. The three tables are replaced, and learned words stay.
