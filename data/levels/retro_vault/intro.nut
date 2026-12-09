// Retro Vault intro card. The text scroller is a full screen of its own, so it
// can show the old Arctic dusk behind the words (the in-level text scroller
// object ignores its background). When it closes, a short title beat plays
// over the old picnic and the level hands control back to the world map.

function initialize()
{
  start_cutscene();
  Tux.deactivate();
  Tux.set_visible(false);
  Effect.sixteen_to_nine(0);

  // Let the level screen reach the top of the screen stack first, or the
  // scroller would be pushed underneath it and only show once the level ended.
  wait(0.2);
  display_text_file("levels/retro_vault/intro.txt");
  wait(0.5);

  Effect.fade_in(0.8);
  Text.set_font("big");
  Text.set_anchor_point(4);
  Text.set_anchor_offset(0, -140);
  Text.set_text(_("The Retro Vault"));
  Text.fade_in(1);
  wait(2.4);
  Text.fade_out(1);
  wait(1.2);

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
