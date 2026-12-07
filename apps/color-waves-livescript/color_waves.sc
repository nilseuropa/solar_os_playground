int main()
{
    enableGraphicMode();
    int phase = 0;
    while (true)
    {
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                int band = (x + y + phase) & 255;
                if (monochrome)
                {
                    int brightness = band >= 128 ? 255 : 0;
                    display[y * stride + x] = color565(brightness, brightness, brightness);
                }
                else
                {
                    display[y * stride + x] = hsv2(band, 255, 255);
                }
            }
        }
        updateDisplay();
        phase = (phase + 4) & 255;
        delay(50);
    }
    return 0;
}
