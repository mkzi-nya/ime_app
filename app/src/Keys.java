package cjtw;

public interface Keys {
  int capsLevel();

  void switchCapsState(boolean lock);

  void sendCJ(String s);

  void openSymbols();
}
