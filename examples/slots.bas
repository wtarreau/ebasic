10 REM SLOT MACHINE - three reels, SPACE pulls the lever
20 RANDOMIZE TIMER
30 DIM SY$(6), SC$(6), FG(6), BG(6), ST(2, 15), P(2), SP(2), PAY(6)
40 FOR I = 0 TO 6: READ SY$(I), FG(I), BG(I), PAY(I)
50 L = LEN(SY$(I)): SC$(I) = LEFT$(SPACE$((12 - L) \ 2) + SY$(I) + SPACE$(12), 12): NEXT
60 DATA CHERRY, 15, 4, 10, LEMON, 0, 6, 8, MELON, 15, 2, 10, PLUM, 15, 5, 15
70 DATA BELL, 14, 1, 20, BAR, 15, 0, 50, 7, 12, 7, 100
80 REM the reels: 4 cherries, 3 lemons, 3 melons, 2 plums, 2 bells, 1 bar, 1 seven
90 FOR R = 0 TO 2: FOR I = 0 TO 15: READ ST(R, I): NEXT: P(R) = INT(RND * 16): NEXT
100 DATA 0, 1, 2, 0, 3, 1, 4, 0, 2, 5, 1, 3, 0, 2, 4, 6
110 DATA 1, 0, 2, 4, 0, 3, 1, 2, 6, 0, 4, 1, 2, 5, 3, 0
120 DATA 2, 0, 1, 3, 0, 4, 2, 6, 1, 0, 2, 5, 3, 1, 4, 0
130 CR = 50: BET = 1: PRINT CHR$(27); "[?25l";
140 GOSUB 8000
200 REM ---- waiting for the player
210 IF CR <= 0 THEN GOSUB 8900: COLOR 14, 4: PRINT "No more coins!  - press a key";: K$ = INPUT$(1): GOTO 7000
220 IF BET > CR THEN BET = CR: GOSUB 8200
230 GOSUB 8900: COLOR 15, 4: PRINT "SPACE: spin   +/-: bet   Q: quit";
240 K$ = INPUT$(1)
250 IF K$ = "+" AND BET < 3 AND BET < CR THEN BET = BET + 1: GOSUB 8200
260 IF K$ = "-" AND BET > 1 THEN BET = BET - 1: GOSUB 8200
270 IF K$ = "q" OR K$ = "Q" THEN 7000
280 IF K$ <> " " AND K$ <> CHR$(13) THEN 240
300 REM ---- spinning, the reels stop one after the other
310 CR = CR - BET: GOSUB 8200: GOSUB 8950: GOSUB 8900: COLOR 15, 4: PRINT "Good luck!";
320 FOR R = 0 TO 2: SP(R) = 12 + R * 8 + INT(RND * 8): NEXT
330 FOR F = 1 TO SP(2)
340 FOR R = 0 TO 2: IF F <= SP(R) THEN P(R) = (P(R) + 1) MOD 16: GOSUB 8500: IF F = SP(R) THEN BEEP
350 NEXT: SLEEP .04 + F / 1000: NEXT
400 REM ---- what did we win?
410 A = ST(0, P(0)): B = ST(1, P(1)): C = ST(2, P(2)): W = 0
420 IF A = B AND B = C THEN W = PAY(A) ELSE IF A = 0 AND B = 0 THEN W = 5 ELSE IF A = 0 THEN W = 2
430 W = W * BET: GOSUB 8950
440 IF W = 0 THEN COLOR 7, 4: PRINT "No luck this time.";: GOTO 200
450 IF W >= 50 * BET THEN GOSUB 8700
460 COLOR 30, 4: PRINT "WINNER!";: COLOR 14, 4: PRINT " You win"; W; "coins";
470 FOR I = 1 TO W: CR = CR + 1: GOSUB 8200: IF I <= 20 THEN BEEP: SLEEP .06
480 NEXT: GOTO 200
7000 COLOR: CLS: PRINT "You leave with"; CR; "coins.": END
8000 REM ---- the machine
8010 COLOR 15, 0: CLS: COLOR 14, 4
8020 FOR Y = 2 TO 23: LOCATE Y, 10: PRINT SPACE$(60);: NEXT
8030 COLOR 30, 4: LOCATE 3, 26: PRINT "*  L U C K Y   S E V E N S  *";
8040 COLOR 15, 0: FOR Y = 5 TO 13: LOCATE Y, 14: PRINT SPACE$(52);: NEXT
8050 COLOR 14, 4: LOCATE 10, 12: PRINT ">";: LOCATE 10, 67: PRINT "<";
8060 FOR R = 0 TO 2: GOSUB 8500: NEXT
8070 COLOR 15, 4: LOCATE 17, 14: PRINT "Three of a kind pay, times the bet:";
8080 FOR I = 0 TO 6: LOCATE 18 + I MOD 4, 14 + (I \ 4) * 26: COLOR FG(I), BG(I): PRINT LEFT$(SY$(I) + "      ", 6);
8090 COLOR 15, 4: PRINT USING " ###"; PAY(I);: NEXT
8100 LOCATE 21, 40: COLOR FG(0), BG(0): PRINT "CHERRY";: COLOR 15, 4: PRINT " first   2";
8110 LOCATE 22, 40: COLOR FG(0), BG(0): PRINT "CHERRY";: COLOR 15, 4: PRINT " x2      5";
8120 GOSUB 8200: RETURN
8200 REM ---- coins and bet
8210 COLOR 14, 4: LOCATE 15, 14: PRINT "Coins:"; CR; "  ";: LOCATE 15, 54: PRINT "Bet:"; BET; " ";: RETURN
8500 REM ---- draws reel R: the payline symbol in color, its neighbours dimmed
8510 X = 16 + R * 17
8520 V = ST(R, (P(R) + 15) MOD 16): COLOR 8, 0: LOCATE 6, X: PRINT SC$(V);
8530 V = ST(R, (P(R) + 1) MOD 16): LOCATE 12, X: PRINT SC$(V);
8540 V = ST(R, P(R)): COLOR FG(V), BG(V): LOCATE 8, X: PRINT SPACE$(12);
8550 LOCATE 9, X: PRINT SPACE$(12);: LOCATE 10, X: PRINT SC$(V);: LOCATE 11, X: PRINT SPACE$(12);
8560 COLOR 15, 0: RETURN
8700 REM ---- jackpot: flashing lights
8710 FOR I = 1 TO 6: COLOR 0, 6 + (I MOD 2): LOCATE 3, 26: PRINT "*  J A C K P O T  !  !  !  *";: BEEP: SLEEP .2: NEXT
8720 COLOR 30, 4: LOCATE 3, 26: PRINT "*  L U C K Y   S E V E N S  *";: GOSUB 8950: RETURN
8900 REM ---- clears the message line
8910 COLOR 15, 4: LOCATE 23, 12: PRINT SPACE$(56);: LOCATE 23, 14: RETURN
8950 REM ---- clears the result line
8960 COLOR 15, 4: LOCATE 16, 12: PRINT SPACE$(56);: LOCATE 16, 14: RETURN
