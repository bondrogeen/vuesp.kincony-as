// Record 2 seconds from the microphone and play the clip back.
if (record('/audio/demo.wav', 2)) {
  wait(2500ms);
  play('/audio/demo.wav');
}
