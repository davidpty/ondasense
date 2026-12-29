#pragma once
// Landscape MADCTL choices, indexed by horizontal and vertical flips.
void orientScreen() {
  constexpr uint8_t rotations[] = {5, 3, 1, 7};
  display.setRotation(rotations[axes & 3]);
  dirty = true;
  Serial.printf("# orientation %u\n", unsigned(axes));
}
void screenBegin() {
  // Turn the panel backlight on before any display or NVS setup can stall.
  pinMode(21, OUTPUT);
  digitalWrite(21, HIGH);
  pinMode(33, OUTPUT);
  digitalWrite(33, HIGH);
  pinMode(25, OUTPUT);
  pinMode(32, OUTPUT);
  pinMode(39, INPUT);
  pinMode(36, INPUT);
  display.init();
  screenLastActivity = millis();
  orientation.begin("csilab", false);
  axes = orientation.getUChar("axes", 0);
  orientScreen();
  display.setTextWrap(false);
  display.fillScreen(bg);
}
void adjustOrientation(char key) {
  if (key == 'Z')
    axes = 0;
  else
    axes ^= key == 'X' ? 1 : key == 'Y' ? 2 : key == 'x' ? 4 : 8;
  orientation.putUChar("axes", axes);
  orientScreen();
}
