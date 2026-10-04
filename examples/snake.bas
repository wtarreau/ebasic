10 REM SNAKE - arrows or W A S D to turn, P pauses, Q quits
20 REM the field is 36 x 19 cells of 2 columns, drawn with colored spaces
30 RANDOMIZE TIMER: HS = 0
40 DIM G%(35, 18), XS%(699), YS%(699)
50 PRINT CHR$(27); "[?25l";
100 REM ---- a new game
110 COLOR 15, 0: CLS
120 COLOR 15, 1: LOCATE 2, 3: PRINT SPACE$(76);: LOCATE 22, 3: PRINT SPACE$(76);
130 FOR Y = 3 TO 21: LOCATE Y, 3: PRINT "  ";: LOCATE Y, 77: PRINT "  ";: NEXT
140 COLOR 15, 0: FOR X = 0 TO 35: FOR Y = 0 TO 18: G%(X, Y) = 0: NEXT Y, X
150 HP = 0: TP = 0: XS%(0) = 10: YS%(0) = 9: HX = 10: HY = 9: G%(HX, HY) = 1
160 DX = 1: DY = 0: MX = 1: MY = 0: GR = 4: SC = 0: LN = 1: QU = 0
170 X = HX: Y = HY: CO = 6: GOSUB 8000
180 GOSUB 8100: GOSUB 8200
190 COLOR 14, 0: LOCATE 23, 3: PRINT "Arrows or W A S D to turn, P pause, Q quit";
200 REM ---- the game loop
210 K$ = INKEY$: WHILE K$ <> "": GOSUB 600: K$ = INKEY$: WEND
220 IF QU THEN 7000
230 NX = HX + DX: NY = HY + DY: MX = DX: MY = DY
240 IF NX < 0 OR NX > 35 OR NY < 0 OR NY > 18 THEN 900
250 EA = G%(NX, NY) = 2
260 IF EA THEN SC = SC + 10: GR = GR + 3: BEEP
270 IF GR THEN GR = GR - 1: LN = LN + 1 ELSE GOSUB 8300
280 IF G%(NX, NY) = 1 THEN 900
290 X = HX: Y = HY: CO = 2: GOSUB 8000
300 HP = (HP + 1) MOD 700: XS%(HP) = NX: YS%(HP) = NY: HX = NX: HY = NY: G%(HX, HY) = 1
310 X = HX: Y = HY: CO = 6: GOSUB 8000
320 IF EA THEN GOSUB 8100: GOSUB 8200
330 D = .15 - LN * .002: IF D < .05 THEN D = .05
340 SLEEP D: GOTO 210
600 REM ---- a key: arrows give CHR$(0) + H, P, M or K
610 IF LEN(K$) = 2 THEN K = INSTR("HPMK", RIGHT$(K$, 1)) ELSE K = INSTR("WSDAwsda", K$): IF K > 4 THEN K = K - 4
620 IF K$ = "q" OR K$ = "Q" THEN QU = 1
630 IF K$ = "p" OR K$ = "P" THEN COLOR 15, 4: LOCATE 12, 35: PRINT " PAUSED ";: K$ = INPUT$(1): GOSUB 8400
640 IF K = 0 THEN RETURN
650 NX = (K = 4) - (K = 3): NY = (K = 1) - (K = 2)
660 IF NX = -MX AND NY = -MY THEN RETURN
670 DX = NX: DY = NY: RETURN
900 REM ---- crashed
910 FOR I = 1 TO 3: X = HX: Y = HY: CO = 4: GOSUB 8000: BEEP: SLEEP .15: CO = 6: GOSUB 8000: SLEEP .15: NEXT
920 IF SC > HS THEN HS = SC
930 COLOR 15, 4: LOCATE 11, 26: PRINT "                            ";
940 LOCATE 12, 26: PRINT USING "     GAME OVER - #####      "; SC;
950 LOCATE 13, 26: PRINT "    Play again (Y/N) ?      ";
960 K$ = INPUT$(1): IF K$ = "y" OR K$ = "Y" THEN 100
970 IF K$ <> "n" AND K$ <> "N" AND K$ <> "q" AND K$ <> "Q" THEN 960
7000 COLOR: CLS: PRINT "Best score:"; HS: END
8000 REM ---- draws cell X, Y with background color CO
8010 COLOR 0, CO: LOCATE Y + 3, X * 2 + 5: PRINT "  ";: RETURN
8100 REM ---- puts food on a free cell
8110 FX = INT(RND * 36): FY = INT(RND * 19): IF G%(FX, FY) THEN 8110
8120 G%(FX, FY) = 2: COLOR 12, 0: LOCATE FY + 3, FX * 2 + 5: PRINT CHR$(3); CHR$(3);: RETURN
8200 REM ---- score
8210 COLOR 14, 0: LOCATE 1, 3: PRINT USING "Score #####    Length ###    Best #####"; SC; LN; HS;: RETURN
8300 REM ---- removes the tail
8310 G%(XS%(TP), YS%(TP)) = 0: X = XS%(TP): Y = YS%(TP): CO = 0: GOSUB 8000: TP = (TP + 1) MOD 700: RETURN
8400 REM ---- redraws the cells under the PAUSED label
8410 Y = 9: FOR X = 15 TO 18: CO = 0: IF G%(X, Y) = 1 THEN CO = 2: IF X = HX AND Y = HY THEN CO = 6
8420 IF G%(X, Y) = 2 THEN COLOR 12, 0: LOCATE Y + 3, X * 2 + 5: PRINT CHR$(3); CHR$(3); ELSE GOSUB 8000
8430 NEXT: RETURN
