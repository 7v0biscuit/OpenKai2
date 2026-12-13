void umulExtended(uint a, uint b, out uint high, out uint low)
{
    uint aLow = a & 0xffffu, aHigh = a >> 16u, bLow = b & 0xffffu, bHigh = b >> 16u;
    uint lowLow = aLow * bLow, lowHigh = aLow * bHigh, highLow = aHigh * bLow, highHigh = aHigh * bHigh;
    uint middle = (lowLow >> 16u) + (lowHigh & 0xffffu) + (highLow & 0xffffu);
    low = (middle << 16u) | (lowLow & 0xffffu);
    high = highHigh + (lowHigh >> 16u) + (highLow >> 16u) + (middle >> 16u);
}
