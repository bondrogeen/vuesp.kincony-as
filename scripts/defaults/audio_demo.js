// Play a short tone and log the current microphone level (0..100).
beep(1000, 150);
wait(500ms);
log('mic', micLevel());
