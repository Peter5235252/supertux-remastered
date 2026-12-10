// Nolok's Menagerie outro card: a thank-you scroller, then back to the world map.

function initialize()
{
  start_cutscene();
  Tux.deactivate();
  Tux.set_visible(false);
  Effect.sixteen_to_nine(0);

  // Let the level screen reach the top of the screen stack first, or the
  // scroller would be pushed underneath it and only show once the level ended.
  wait(0.2);
  display_text_file("levels/menagerie/outro.txt");
  wait(0.5);

  Effect.fade_out(1);
  wait(1.2);
  Tux.set_visible(true);
  end_cutscene();
  stop_music(0.5);
  wait(0.6);
  Level.finish(true);
}

function trigger_state(state)
{
  if (state == "start")
    initialize();
}
