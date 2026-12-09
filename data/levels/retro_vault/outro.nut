// Retro Vault outro card: a thank-you scroller, then back to the world map.

function initialize()
{
  start_cutscene();
  Tux.deactivate();
  Tux.set_visible(false);
  Effect.sixteen_to_nine(0);

  display_text_file("levels/retro_vault/outro.txt");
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
