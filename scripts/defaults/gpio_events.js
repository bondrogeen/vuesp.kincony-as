// GPIO examples on free pins GPIO9 and GPIO14.
// Events come from ports with "isButton" enabled on the GPIO page.

// Click: toggle GPIO9.
on('btn_c', (gpio, value) => {
  $p9 = $p9 ? 0 : 255;
  log('btn_c', gpio, value, $p9);
});

// Long press: toggle GPIO14.
on('btn_l', (gpio, value) => {
  $p14 = $p14 ? 0 : 255;
  log('btn_l', gpio, value, $p14);
});

// Repeat while held: write the GPIO and value to the log.
on('btn_r', (gpio, value) => {
  log('btn_r', gpio, value);
});
