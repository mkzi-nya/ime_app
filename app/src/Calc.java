package cjtw;

import java.math.*;

final class Calc {
  static final int LIMIT = 10000;
  static final String[] ranks = {
    "", "万", "亿", "兆", "京", "垓", "秭", "穰", "沟", "涧", "正", "载", "极", "恒河沙", "阿僧祇", "那由他", "不可思议",
    "无量大数"
  };
  static final java.util.regex.Pattern number =
      java.util.regex.Pattern.compile("-?(?:[0-9]++(?:\\.[0-9]*+)?|\\.[0-9]++)(?:[eE][+-]?[0-9]++)?");
  static String input;
  static String[] choices;

  static void clear() {
    input = null;
    choices = null;
  }

  static void set(String s) {
    input = s;
    choices = null;
    if (s.isEmpty()) return;
    try {
      if (number.matcher(s).matches()
          && s.length() <= LIMIT + 2
          && s.indexOf('e') < 0
          && s.indexOf('E') < 0) {
        choices = new String[] {chinese(s, false), chinese(s, true)};
      } else {
        if (s.length() > 96) return;
        Calc c = new Calc();
        c.expr = s;
        BigDecimal n = c.sum();
        if (c.i != s.length()) return;
        String answer = formatResult(n);
        choices = new String[] {s + "=" + answer, answer};
      }
    } catch (ArithmeticException | IllegalArgumentException ignored) {
    }
  }

  /** Formats calculator output without exposing binary or DECIMAL128 noise. */
  static String formatResult(BigDecimal value) {
    if (value.signum() == 0) return "0";
    BigDecimal magnitude = value.abs();
    // Preserve a meaningful very small result in scientific notation instead of
    // rounding it all the way to zero when ten fractional places are requested.
    if (magnitude.compareTo(BigDecimal.ONE.scaleByPowerOfTen(-10)) < 0)
      return value.stripTrailingZeros().toString();
    return value.setScale(10, RoundingMode.HALF_UP).stripTrailingZeros().toPlainString();
  }

  static String chinese(String s, boolean big) {
    String d = big ? "零壹贰叁肆伍陆柒捌玖" : "零一二三四五六七八九", unit = big ? " 拾佰仟" : " 十百千";
    boolean negative = s.startsWith("-");
    int begin = negative ? 1 : 0, dot = s.indexOf('.'), end = dot < 0 ? s.length() : dot;
    while (begin < end - 1 && s.charAt(begin) == '0') begin++;
    StringBuilder out = new StringBuilder(s.length() * 2 + 20);
    if (negative) out.append("负");
    int start = out.length();
    if (end - begin > 4 * ranks.length) {
      String digits = s.substring(begin, end) + (dot < 0 ? "" : s.substring(dot + 1));
      int last = digits.length() - 1;
      while (last > 0 && digits.charAt(last) == '0') last--;
      out.append(d.charAt(digits.charAt(0) - 48));
      if (last > 0) out.append('点');
      for (int k = 1; k <= last; k++) out.append(d.charAt(digits.charAt(k) - 48));
      return out.append(big ? "乘以壹拾的" : "乘以十的")
          .append(chinese(Integer.toString(end - begin - 1), big))
          .append("次方")
          .toString();
    }
    boolean zero = false, group = false;
    for (int j = begin; j < end; j++) {
      int n = s.charAt(j) - 48, p = end - 1 - j, r = p % 4;
      if (n == 0) zero = true;
      else {
        if (zero && out.length() > start) out.append('零');
        if (big || n != 1 || r != 1 || out.length() > start) out.append(d.charAt(n));
        if (r > 0) out.append(unit.charAt(r));
        zero = false;
        group = true;
      }
      if (r == 0 && group) {
        out.append(ranks[p / 4]);
        group = false;
      }
    }
    if (out.length() == start) out.append("零");
    if (dot >= 0) {
      out.append('点');
      for (int j = dot + 1; j < s.length(); j++) out.append(d.charAt(s.charAt(j) - 48));
    }
    return out.toString();
  }

  static boolean append(String s) {
    String v = input + s;
    if (v.length() > 96) {
      int n = v.length() - (v.startsWith("-") ? 1 : 0) - (v.indexOf('.') >= 0 ? 1 : 0);
      if (n > LIMIT
          || !number.matcher(v.endsWith(".") ? v.substring(0, v.length() - 1) : v).matches())
        return false;
    }
    set(v);
    return true;
  }

  static String[] previews() {
    String[] labels = choices.clone();
    for (int i = 0; i < labels.length; i++) {
      String s = labels[i];
      if (s.length() > 32) labels[i] = s.substring(0, 12) + "…" + s.substring(s.length() - 10);
    }
    return labels;
  }

  int i;
  String expr;

  boolean eat(char ch) {
    if (i == expr.length() || expr.charAt(i) != ch) return false;
    i++;
    return true;
  }

  BigDecimal atom() {
    if (eat('-')) return atom().negate();
    if (eat('+')) return atom();
    if (eat('(')) {
      BigDecimal n = sum();
      if (!eat(')')) throw new IllegalArgumentException();
      return n;
    }
    int start = i;
    while (i < expr.length() && "0123456789.".indexOf(expr.charAt(i)) >= 0) i++;
    if (i < expr.length() && (expr.charAt(i) == 'e' || expr.charAt(i) == 'E')) {
      i++;
      if (i < expr.length() && (expr.charAt(i) == '+' || expr.charAt(i) == '-')) i++;
      int exponent = i;
      while (i < expr.length() && Character.isDigit(expr.charAt(i))) i++;
      if (i == exponent) throw new IllegalArgumentException();
    }
    if (i == expr.length() && expr.endsWith(".")) throw new IllegalArgumentException();
    return new BigDecimal(expr.substring(start, i));
  }

  BigDecimal product() {
    BigDecimal n = atom();
    while (true) {
      if (eat('*')) n = n.multiply(atom());
      else if (eat('/')) {
        BigDecimal b = atom();
        try {
          n = n.divide(b);
        } catch (ArithmeticException ex) {
          n = n.divide(b, MathContext.DECIMAL128);
        }
      } else return n;
    }
  }

  BigDecimal sum() {
    BigDecimal n = product();
    while (true) {
      if (eat('+')) n = n.add(product());
      else if (eat('-')) n = n.subtract(product());
      else return n;
    }
  }
}
