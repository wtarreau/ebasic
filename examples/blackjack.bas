10 REM BLACKJACK - dealer stands on 17, blackjack pays 3:2, double on two cards
30 RANDOMIZE TIMER
40 DIM D%(51), P%(11), Q%(11), R$(12), S$(3)
50 FOR I = 0 TO 12: READ R$(I): NEXT
60 FOR I = 0 TO 3: S$(I) = CHR$(VAL(MID$("6345", I + 1, 1))): REM the PC's suits
70 NEXT
80 DATA 2, 3, 4, 5, 6, 7, 8, 9, 10, J, Q, K, A
90 M = 100: GOSUB 9000: PRINT CHR$(27); "[?25l";
100 REM ---- a new round
110 GOSUB 8000
120 IF M <= 0 THEN GOSUB 8900: PRINT "You are broke!   - press a key";: K$ = INPUT$(1): GOTO 7000
130 GOSUB 8900: COLOR 14, 2: PRINT "You have $"; MID$(STR$(M), 2); " - your bet (0 quits)";: COLOR 15, 2: INPUT B
140 PRINT CHR$(27); "[?25l";: IF B = 0 THEN 7000
150 IF B < 0 OR B > M OR B <> INT(B) THEN 130
160 IF DP > 36 THEN GOSUB 9000: GOSUB 8900: PRINT "Shuffling...";: SLEEP 1
170 PN = 0: QN = 0: HID = 1
180 GOSUB 9100: P%(PN) = C: PN = PN + 1: GOSUB 8500: SLEEP .3
190 GOSUB 9100: Q%(QN) = C: QN = QN + 1: GOSUB 8500: SLEEP .3
200 GOSUB 9100: P%(PN) = C: PN = PN + 1: GOSUB 8500: SLEEP .3
210 GOSUB 9100: Q%(QN) = C: QN = QN + 1: GOSUB 8500
220 W = 0: GOSUB 8700: PT = T: W = 1: GOSUB 8700: DT = T
230 IF PT = 21 OR DT = 21 THEN 400
300 REM ---- the player
310 GOSUB 8900: COLOR 14, 2: PRINT "(H)it  (S)tand";: IF PN = 2 AND M >= 2 * B THEN PRINT "  (D)ouble";
320 COLOR 15, 2: PRINT " ?";
330 K = INSTR("HhSsDd", INPUT$(1)): IF K = 0 OR (K > 4 AND (PN > 2 OR M < 2 * B)) THEN 330
340 IF K > 4 THEN B = 2 * B
350 IF K = 3 OR K = 4 THEN 400
360 GOSUB 9100: P%(PN) = C: PN = PN + 1: GOSUB 8500: W = 0: GOSUB 8700: PT = T
370 IF PT > 21 THEN HID = 0: GOSUB 8500: GOTO 600
380 IF K > 4 OR PT = 21 THEN 400
390 GOTO 310
400 REM ---- the dealer
410 HID = 0: GOSUB 8500: W = 1: GOSUB 8700: DT = T
420 IF PT = 21 AND PN = 2 THEN 500
430 IF DT = 21 AND QN = 2 THEN M$ = "The dealer has blackjack.": G = -B: GOTO 700
440 IF DT >= 17 THEN 460
450 SLEEP .7: GOSUB 9100: Q%(QN) = C: QN = QN + 1: GOSUB 8500: W = 1: GOSUB 8700: DT = T: GOTO 440
460 IF DT > 21 THEN M$ = "The dealer busts, you win!": G = B: GOTO 700
470 IF DT > PT THEN 600
480 IF DT = PT THEN 680
490 M$ = "You win!": G = B: GOTO 700
500 IF DT = 21 AND QN = 2 THEN 680
510 M$ = "BLACKJACK!": G = INT(B * 1.5): GOTO 700
600 M$ = "You lose.": IF PT > 21 THEN M$ = "Busted!"
610 G = -B: GOTO 700
680 M$ = "Push.": G = 0
700 M = M + G: GOSUB 8900: IF G > 0 THEN COLOR 30, 2 ELSE IF G < 0 THEN COLOR 12, 2 ELSE COLOR 15, 2
710 PRINT M$;: COLOR 15, 2: IF G > 0 THEN PRINT "  +$"; MID$(STR$(G), 2); ELSE IF G < 0 THEN PRINT "  -$"; MID$(STR$(-G), 2);
720 PRINT "   - press a key";: K$ = INPUT$(1): GOTO 100
7000 COLOR: CLS: PRINT "You leave the table with $"; MID$(STR$(M), 2); ".": END
8000 REM ---- the table
8010 COLOR 15, 2: CLS: COLOR 14, 1: PRINT SPACE$(80);: LOCATE 1, 32: PRINT "B L A C K J A C K";
8020 COLOR 15, 2: LOCATE 3, 3: PRINT "Dealer";: LOCATE 11, 3: PRINT "You";
8030 COLOR 7, 2: LOCATE 23, 3: PRINT "Blackjack pays 3:2 - the dealer stands on 17";: COLOR 15, 2: RETURN
8500 REM ---- shows the hands
8510 FOR K = 0 TO QN - 1: C = Q%(K): IF K = 1 AND HID THEN C = -1
8520 Y = 4: X = 3 + (K MOD 9) * 8: GOSUB 8800: NEXT
8530 FOR K = 0 TO PN - 1: C = P%(K): Y = 12: X = 3 + (K MOD 9) * 8: GOSUB 8800: NEXT
8540 W = 0: GOSUB 8700: LOCATE 11, 8: PRINT "("; MID$(STR$(T), 2); ")  ";
8550 LOCATE 3, 10: IF HID THEN PRINT "     "; ELSE W = 1: GOSUB 8700: PRINT "("; MID$(STR$(T), 2); ")  ";
8560 RETURN
8700 REM ---- value of the hand of the player (W=0) or the dealer (W=1) in T
8710 T = 0: AC = 0: N = PN: IF W THEN N = QN
8720 FOR I = 0 TO N - 1: IF W THEN C = Q%(I) ELSE C = P%(I)
8730 V = C MOD 13 + 2: IF V = 14 THEN V = 11: AC = AC + 1 ELSE IF V > 10 THEN V = 10
8740 T = T + V: NEXT
8750 IF T > 21 AND AC > 0 THEN T = T - 10: AC = AC - 1: GOTO 8750
8760 RETURN
8800 REM ---- draws card C at Y, X: its face in a single frame, its back (C < 0) in a double one
8810 IF C >= 0 THEN 8820
8812 COLOR 15, 1: LOCATE Y, X: PRINT CHR$(201); STRING$(5, 205); CHR$(187);
8814 FOR J = 1 TO 3: LOCATE Y + J, X: PRINT CHR$(186); MID$("/\/\/\/\", 1 + J MOD 2, 5); CHR$(186);: NEXT
8816 LOCATE Y + 4, X: PRINT CHR$(200); STRING$(5, 205); CHR$(188);: COLOR 15, 2: RETURN
8820 SU = C \ 13: F = 0: IF SU = 1 OR SU = 2 THEN F = 4
8830 RK$ = R$(C MOD 13): COLOR 0, 7: LOCATE Y, X: PRINT CHR$(218); STRING$(5, 196); CHR$(191);: LOCATE Y + 4, X: PRINT CHR$(192); STRING$(5, 196); CHR$(217);
8840 FOR J = 1 TO 3: LOCATE Y + J, X: PRINT CHR$(179);: COLOR F, 7: IF J = 1 THEN PRINT LEFT$(RK$ + "    ", 5); ELSE IF J = 2 THEN PRINT "  "; S$(SU); "  "; ELSE PRINT RIGHT$("    " + RK$, 5);
8850 COLOR 0, 7: PRINT CHR$(179);: NEXT: COLOR 15, 2: RETURN
8900 REM ---- clears the message line
8910 LOCATE 20, 3: COLOR 15, 2: PRINT SPACE$(76);: LOCATE 20, 3: RETURN
9000 REM ---- shuffles the deck
9010 FOR I = 0 TO 51: D%(I) = I: NEXT
9020 FOR I = 51 TO 1 STEP -1: J = INT(RND * (I + 1)): SWAP D%(I), D%(J): NEXT
9030 DP = 0: RETURN
9100 C = D%(DP): DP = DP + 1: RETURN
