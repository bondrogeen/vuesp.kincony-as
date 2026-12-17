// Log received NEC IR codes. The VM event carries the raw 32-bit code as int32.
on('ir', (code) => {
  log('ir', code);
});
