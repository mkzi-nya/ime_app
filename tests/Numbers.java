package cjtw;

class Numbers {
  public static void main(String[] args) {
    for (String s :
        new String[] {
          "114514",
          "0.0123",
          "1+1",
          "1" + "0".repeat(16),
          "1" + "0".repeat(68),
          "1" + "0".repeat(72),
          "1" + "0".repeat(9999),
          "9".repeat(10000)
        }) {
      Calc.set("");
      if (!Calc.append(s)) throw new Error();
      System.out.println(
          s.length()
              + " "
              + java.util.Arrays.toString(Calc.previews())
              + " "
              + Calc.choices[0].length());
    }
    if (Calc.append("0")) throw new Error();
  }
}
