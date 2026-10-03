10 REM Guess the number
20 RANDOMIZE TIMER
30 N = INT(RND * 100) + 1: T = 0
40 PRINT "I am thinking of a number between 1 and 100."
50 INPUT "Your guess"; G: T = T + 1
60 IF G < N THEN PRINT "Too small.": GOTO 50
70 IF G > N THEN PRINT "Too big.": GOTO 50
80 PRINT "Found in"; T; "tries!"
90 INPUT "Again (Y/N)"; A$: IF LEFT$(A$, 1) = "Y" OR LEFT$(A$, 1) = "y" THEN 30
