# NUCLEO-L432KC mating orientation

The carrier's socket map is defined for a face-up NUCLEO-L432KC mounted on the top side of the carrier with the USB connector pointing right. Rotate the NUCLEO clockwise by 90 degrees from the UM1956 top-view orientation. In this position, CN3 is the upper connector and mates with J1; CN4 is the lower connector and mates with J2.

The board silkscreen says `NUCLEO USB RIGHT` to prevent reversed assembly. The connector checker validates J1/CN3 above J2/CN4 and checks the pin-to-net assignments against ST UM1956 Rev 6.

**Not yet a fabrication sign-off:** a 1:1 printed overlay and physical NUCLEO sample-fit check must still be completed. The committed STEP model represents the carrier and its sockets, not a physically validated NUCLEO mating assembly.
