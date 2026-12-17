// Demo sequence: blink free GPIO9 three times, then leave it off.
// Change 9 to another free GPIO (0..39 are addressable as $pN).

$p9 = 0;
$u0 = 0;
while ($u0 < 3) {
  $p9 = 255;
  wait(300ms);
  $p9 = 0;
  wait(300ms);
  $u0 = $u0 + 1;
}

$p9 = 0;
log('gpio_demo done');
