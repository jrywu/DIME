# Replace the supplied character frequency table

The new TCFreq.cin contains 8,790 characters. The language model gives scores for 6,681 characters. Traditional and Simplified equivalents give scores for 2,109 more characters. The file orders the scores from highest to lowest and uses Unicode order for equal scores.

DIME 1.3 has no caller of GetTCFreq, so no active function uses this table. The patch changes the supplied file and its copyright-page entry. The package includes the license and source details in Phrase-LICENSE.txt.
