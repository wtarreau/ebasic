1 ' ON PIN(n [, edge]) GOSUB on the Unix port's simulated pins, and the
2 ' errors of ON KEY / KEY n (the keys themselves: tests/pty_onkey.py)
10 ON PIN(3, 1) GOSUB 1000: PIN(3) ON
20 PIN 3, 1: SLEEP 0.1: PRINT "rise"; E
30 PIN 3, 0: SLEEP 0.1: PRINT "fall ignored"; E
40 ON PIN(3) GOSUB 1000: PIN(3) ON
50 PIN 3, 1: SLEEP 0.1: PIN 3, 0: SLEEP 0.1: PRINT "both"; E
60 PIN(3) STOP: PIN 3, 1: SLEEP 0.1: PRINT "held"; E: PIN(3) ON: PRINT "on"; E
70 PIN(3) OFF: PIN 3, 0: SLEEP 0.1: PIN(3) ON: SLEEP 0.1: PRINT "off"; E
80 ON PIN(3) GOSUB 0: PIN 3, 1: SLEEP 0.1: PRINT "gone"; E
90 PRINT PIN(3)
100 ON ERROR GOTO 2000
110 ON PIN(40) GOSUB 1000
120 PIN(5) ON
130 ON KEY(21) GOSUB 1000
140 KEY 12, "x"
150 KEY(3) LIST
160 ON PIN(3, 3) GOSUB 1000
170 END
1000 E = E + 1: RETURN
2000 PRINT "error"; ERR; "in"; ERL: RESUME NEXT
