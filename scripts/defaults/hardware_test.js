// Hardware check: speaker beep, RGB strips, microphone level.
log('hw test start');
beep(880, 200);
rgb(0, '#FF0000');
rgb(1, '#00FF00');
wait(300ms);
rgb(0, '#0000FF');
rgb(1, '#FFFFFF');
beep(1320, 200);
wait(500ms);
log('mic', micLevel());
rgb(-1, '');
log('hw test done');
