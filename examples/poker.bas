10 REM VIDEO POKER - Jacks or Better: hold cards with 1-5, then draw
30 RANDOMIZE TIMER
40 DIM D%(51), H%(4), K%(4), N%(12), R$(12), S$(3), PN$(9), PV(9)
50 FOR I = 0 TO 12: READ R$(I): NEXT
60 FOR I = 0 TO 3: S$(I) = CHR$(VAL(MID$("6345", I + 1, 1))): REM the PC's suits
70 NEXT
80 FOR I = 1 TO 9: READ PN$(I), PV(I): NEXT
90 DATA 2, 3, 4, 5, 6, 7, 8, 9, 10, J, Q, K, A
100 DATA Jacks or better, 1, Two pair, 2, Three of a kind, 3, Straight, 4
110 DATA Flush, 6, Full house, 9, Four of a kind, 25, Straight flush, 50
120 DATA Royal flush, 250
130 CR = 100: BET = 1: PRINT CHR$(27); "[?25l";
200 REM ---- a new hand
210 GOSUB 8000
220 IF CR <= 0 THEN GOSUB 8900: PRINT "No more credits!   - press a key";: K$ = INPUT$(1): GOTO 7000
230 IF BET > CR THEN BET = CR: GOSUB 8100: GOSUB 8200
240 GOSUB 8900: PRINT "+/- bet,  SPACE deals,  Q quits";
250 K$ = INPUT$(1)
260 IF K$ = "+" AND BET < 5 AND BET < CR THEN BET = BET + 1: GOSUB 8100: GOSUB 8200
270 IF K$ = "-" AND BET > 1 THEN BET = BET - 1: GOSUB 8100: GOSUB 8200
280 IF K$ = "q" OR K$ = "Q" THEN 7000
290 IF K$ <> " " AND K$ <> CHR$(13) THEN 250
300 CR = CR - BET: GOSUB 8200: GOSUB 9000
310 FOR I = 0 TO 4: H%(I) = D%(I): GOSUB 8800: BEEP: SLEEP .15: NEXT: DP = 5
320 GOSUB 8600: GOSUB 8100
400 REM ---- holding cards
410 GOSUB 8900: PRINT "1-5 hold or release a card,  SPACE draws";
420 K$ = INPUT$(1): K = INSTR("12345", K$)
430 IF K THEN I = K - 1: K%(I) = NOT K%(I): GOSUB 8850: GOTO 420
440 IF K$ <> " " AND K$ <> CHR$(13) THEN 420
450 FOR I = 0 TO 4: IF K%(I) = 0 THEN X = 9 + I * 13: GOSUB 8870: SLEEP .1
460 NEXT
470 FOR I = 0 TO 4: IF K%(I) = 0 THEN H%(I) = D%(DP): DP = DP + 1: GOSUB 8800: BEEP: SLEEP .15
480 NEXT
490 GOSUB 8600: GOSUB 8100: GOSUB 8900
500 IF HV = 0 THEN COLOR 7, 2: PRINT "No win.";: GOTO 540
510 W = PV(HV) * BET: IF HV = 9 AND BET = 5 THEN W = 4000
520 COLOR 30, 2: PRINT PN$(HV); "!";: COLOR 15, 2: PRINT "  You win"; W; "credits";
530 FOR I = 1 TO W: CR = CR + 1: GOSUB 8200: IF W < 30 THEN BEEP: SLEEP .05
535 NEXT
540 COLOR 15, 2: PRINT "   - press a key";: K$ = INPUT$(1): GOTO 200
7000 COLOR: CLS: PRINT "You cash out"; CR; "credits.": END
8000 REM ---- the screen
8010 COLOR 15, 2: CLS: COLOR 14, 1: PRINT SPACE$(80);: LOCATE 1, 30: PRINT "V I D E O   P O K E R";
8020 HV = 0: GOSUB 8100: GOSUB 8200
8030 FOR I = 0 TO 4: X = 9 + I * 13: GOSUB 8870: K%(I) = 0: GOSUB 8850
8040 COLOR 14, 2: LOCATE 21, X + 4: PRINT MID$(STR$(I + 1), 2);: NEXT
8050 COLOR 15, 2: RETURN
8100 REM ---- pay table for the bet, the hand HV highlighted
8110 FOR I = 9 TO 1 STEP -1: LOCATE 13 - I, 20: IF I = HV THEN COLOR 0, 6 ELSE COLOR 14, 1
8120 PRINT USING " \             \  ##### "; PN$(I); PV(I) * BET - (I = 9 AND BET = 5) * 2750;
8130 NEXT: COLOR 15, 2: RETURN
8200 REM ---- credits and bet
8210 COLOR 15, 2: LOCATE 4, 52: PRINT "Credits:"; CR; "   ";: LOCATE 6, 52: PRINT "Bet:    "; BET; "   ";: RETURN
8600 REM ---- evaluates the hand H%() into HV (0: nothing, 9: royal flush)
8610 FOR I = 0 TO 12: N%(I) = 0: NEXT: FL = -1: SU = H%(0) \ 13: LO = 12: HI = 0
8620 FOR I = 0 TO 4: R = H%(I) MOD 13: N%(R) = N%(R) + 1: IF H%(I) \ 13 <> SU THEN FL = 0
8630 IF R < LO THEN LO = R
8640 IF R > HI THEN HI = R
8650 NEXT
8660 P = 0: T3 = 0: T4 = 0: JB = 0
8670 FOR I = 0 TO 12: IF N%(I) = 2 THEN P = P + 1: IF I >= 9 THEN JB = -1
8680 IF N%(I) = 3 THEN T3 = -1
8690 IF N%(I) = 4 THEN T4 = -1
8700 NEXT
8710 ST = 0: IF P = 0 AND T3 = 0 AND T4 = 0 THEN IF HI - LO = 4 THEN ST = -1 ELSE IF N%(12) AND N%(0) AND N%(1) AND N%(2) AND N%(3) THEN ST = -1
8720 HV = 0: IF ST AND FL THEN HV = 8: IF LO = 8 THEN HV = 9
8730 IF HV = 0 THEN IF T4 THEN HV = 7 ELSE IF T3 AND P THEN HV = 6 ELSE IF FL THEN HV = 5 ELSE IF ST THEN HV = 4 ELSE IF T3 THEN HV = 3 ELSE IF P = 2 THEN HV = 2 ELSE IF JB THEN HV = 1
8740 RETURN
8800 REM ---- draws card I of the hand
8810 C = H%(I): Y = 14: X = 9 + I * 13: SU = C \ 13: F = 0: IF SU = 1 OR SU = 2 THEN F = 4
8820 RK$ = R$(C MOD 13): COLOR 0, 7: LOCATE Y, X: PRINT CHR$(218); STRING$(7, 196); CHR$(191);: LOCATE Y + 4, X: PRINT CHR$(192); STRING$(7, 196); CHR$(217);
8830 FOR J = 1 TO 3: LOCATE Y + J, X: PRINT CHR$(179);: COLOR F, 7: IF J = 1 THEN PRINT LEFT$(RK$ + "      ", 7); ELSE IF J = 2 THEN PRINT "   "; S$(SU); "   "; ELSE PRINT RIGHT$("      " + RK$, 7);
8840 COLOR 0, 7: PRINT CHR$(179);: NEXT: COLOR 15, 2: RETURN
8850 REM ---- HELD label under card I
8855 LOCATE 20, 9 + I * 13: IF K%(I) THEN COLOR 14, 4: PRINT "  HELD   "; ELSE COLOR 15, 2: PRINT SPACE$(9);
8860 COLOR 15, 2: RETURN
8870 REM ---- back of a card at column X
8875 COLOR 15, 1: LOCATE 14, X: PRINT CHR$(201); STRING$(7, 205); CHR$(187);: FOR J = 1 TO 3: LOCATE 14 + J, X: PRINT CHR$(186); MID$("/\/\/\/\/\", 1 + J MOD 2, 7); CHR$(186);: NEXT
8880 LOCATE 18, X: PRINT CHR$(200); STRING$(7, 205); CHR$(188);: COLOR 15, 2: RETURN
8900 REM ---- clears the message line
8910 LOCATE 23, 3: COLOR 15, 2: PRINT SPACE$(76);: LOCATE 23, 3: RETURN
9000 REM ---- shuffles the deck
9010 FOR I = 0 TO 51: D%(I) = I: NEXT
9020 FOR I = 51 TO 1 STEP -1: J = INT(RND * (I + 1)): SWAP D%(I), D%(J): NEXT
9030 RETURN
