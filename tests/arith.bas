10 REM operators, precedence and number formatting
20 PRINT 1 + 2 * 3, (1 + 2) * 3, 2 ^ 3 ^ 2, -2 ^ 2, 2 ^ -1
30 PRINT 7 / 2, 7 \ 2, -7 \ 2, 7 MOD 3, -7 MOD 3, 7.6 \ 2
40 PRINT 1 < 2, 1 > 2, 1 <= 1, 1 >= 2, 1 <> 2, 2 = 2, 1 >< 1, 3 =< 2
50 PRINT NOT 0, NOT -1, 12 AND 10, 12 OR 10, 12 XOR 10, 0 EQV 0, -1 IMP 0
60 PRINT 1 + 2 = 3 AND 4 > 3, NOT 1 = 2, "A" < "B", "AB" < "A", "X" = "X"
70 PRINT 1/3, 2/3, 10/3, 1E7, 1E6, 12345678!, 1234567
80 PRINT .1, .01, .001, .00123, 123.456, -.5, 1.5E-20, 1E20, 4294967295#
90 PRINT 2147483647 + 1, 65536 * 65536, -2147483647 - 2, 100000 * 3
100 PRINT 0.1 + 0.2, 1 - 0.9, 9999999.6, 99999.99, 3.1415926535
110 PRINT &HFF, &H7FFFFFFF, &O777, &H10 + 1, 1E3, 1.5D2, 25%
120 A = 5: B% = 7.5: C! = 1 / 4: D# = 2: PRINT A; B%; C!; D#; A + B% * C!
130 PRINT ABS(-3), ABS(-2.5), INT(2.7), INT(-2.7), FIX(-2.7), SGN(-4), SGN(0), CINT(2.5), CINT(-2.5)
140 PRINT SQR(16), SQR(2), 2 ^ .5, 10 ^ 2, 2 ^ 31, 3 ^ -2
150 PRINT SIN(0), COS(0), TAN(.5), ATN(1) * 4, SIN(3.14159265 / 6)
160 PRINT EXP(1), EXP(0), LOG(1), LOG(EXP(2)), EXP(-10), LOG(1000) / LOG(10)
170 PRINT CSNG(1) / 3, CDBL(2), VAL("1E3"), VAL("&H10"), VAL("abc"), VAL("  -12.5xyz")
180 X = 10: X = X + 1: X = X * 2: PRINT X, X / 4, -X
