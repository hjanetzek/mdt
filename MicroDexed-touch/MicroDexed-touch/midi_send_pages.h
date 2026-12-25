// ============================================================================
//  MIDI SEND BANK and MIDI SEND VOICE (included by UI.cpp)
//
//    one card per value; turn = change it, push = the next one, the last one
//    sends; a tap selects a card, SEND sends at once
// ============================================================================

struct SendPage {                               // on the heap while the page is open
  bool voice;                                   // one voice, not the whole bank
  uint8_t field;                                // 0 bank, 1 voice, 2 channel
  uint8_t pool, bank, voice_no, channel;
  char bank_name[BANK_NAME_LEN], voice_name[VOICE_NAME_LEN];
};
static SendPage* snp = nullptr;

constexpr uint8_t SNP_CARD_Y = 33, SNP_CARD_H = 42, SNP_STATUS_Y = 185;

FLASHMEM static bool snp_empty() { return snp->bank_name[0] == '\0' || strcmp(snp->bank_name, sError) == 0; }
FLASHMEM static uint8_t snp_row(uint8_t field) { return !snp->voice && field == 2 ? 1 : field; }

FLASHMEM static void snp_read_names()
{
  if (!get_bank_name(snp->pool, snp->bank, snp->bank_name)) strlcpy(snp->bank_name, sError, sizeof(snp->bank_name));
  if (snp->voice && (snp_empty() || !get_voice_name(snp->pool, snp->bank, snp->voice_no, snp->voice_name)))
    snp->voice_name[0] = '\0';
}

FLASHMEM static void snp_draw_card(uint8_t field)
{
  if (field == 1 && !snp->voice) return;
  const bool on = field == snp->field;
  const uint16_t bg = on ? DX_DARKCYAN : GREY4;
  const int16_t y = SNP_CARD_Y + snp_row(field) * (SNP_CARD_H + 5);
  char line[28];
  pk_fill(0, y, DISPLAY_WIDTH, SNP_CARD_H, bg);
  pk_fill(0, y, 3, SNP_CARD_H, on ? COLOR_PITCHSMP : GREY3);
  pk_text(12, y + 5, field == 0 ? PSTR("BANK") : field == 1 ? PSTR("VOICE") : PSTR("TO MIDI CHANNEL"), 15, on ? COLOR_SYSTEXT : GREY1, bg);
  if (field == 0) snprintf(line, sizeof(line), PSTR("%02d  %s"), snp->bank, snp_empty() ? "- EMPTY -" : snp->bank_name);
  else if (field == 1) snprintf(line, sizeof(line), PSTR("%02d  %s"), snp->voice_no + 1, snp->voice_name[0] ? snp->voice_name : "-");
  else snprintf(line, sizeof(line), PSTR("%02d"), snp->channel);
  pk_text2(12, y + 19, line, 24, field == 0 && snp_empty() ? GREY1 : COLOR_SYSTEXT, bg);
}

FLASHMEM static void snp_draw_buttons()
{
  TouchButton::drawButton(GRID.X[1], GRID.Y[5], "", "-", TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[2], GRID.Y[5], "", "+", TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("SEND"), snp->voice ? PSTR("VOICE") : PSTR("BANK"), snp_empty() ? TouchButton::BUTTON_INACTIVE : TouchButton::BUTTON_ACTIVE);
}

FLASHMEM static void snp_status()
{
  if (snp_empty()) pk_status(0, SNP_STATUS_Y, DISPLAY_WIDTH, PSTR("EMPTY"), GREY2, PSTR("NO BANK IN THIS SLOT"), GREY1);
  else pk_status(0, SNP_STATUS_Y, DISPLAY_WIDTH, PSTR("READY"), GREEN, snp->field == 2 ? PSTR("PUSH OR TOUCH SEND") : PSTR("TURN: SELECT   PUSH: NEXT"), COLOR_SYSTEXT);
}

FLASHMEM static void snp_change(int d)
{
  if (snp->field == 0) snp->bank = constrain((int)snp->bank + d, 0, MAX_BANKS - 1);
  else if (snp->field == 1) snp->voice_no = constrain((int)snp->voice_no + d, 0, MAX_VOICES - 1);
  else snp->channel = constrain((int)snp->channel + d, 1, 16);
  if (snp->field < 2) {
    const bool was_empty = snp_empty();
    snp_read_names();
    if (was_empty != snp_empty()) snp_draw_buttons();
    if (snp->field == 0) snp_draw_card(1);
  }
  snp_draw_card(snp->field);
  snp_status();
}

FLASHMEM static void snp_select(uint8_t field)
{
  const uint8_t old = snp->field;
  snp->field = field;
  snp_draw_card(old);
  snp_draw_card(field);
  snp_status();
}

FLASHMEM static void snp_send()
{
  if (snp_empty()) return;
  char path[FILENAME_LEN + 20], line[40];
  snprintf(path, sizeof(path), PSTR("/%s/%d/%d/%s.syx"), DEXED_CONFIG_PATH, snp->pool, snp->bank, snp->bank_name);
  snprintf(line, sizeof(line), PSTR("CHANNEL %02d"), snp->channel);
  pk_status(0, SNP_STATUS_Y, DISPLAY_WIDTH, PSTR("SENDING"), RED, line, COLOR_SYSTEXT);
  bool ok = false;
  File sysex = SD.open(path);
  if (sysex) {
    if (snp->voice) {
      uint8_t voice_data[155], packed[128];
      sysex.seek(6 + snp->voice_no * 128);
      ok = sysex.read(packed, sizeof(packed)) == (int)sizeof(packed);
      if (ok) {
        MicroDexed[selected_instance_id]->decodeVoice(voice_data, packed);
        send_sysex_voice(snp->channel, voice_data);
      }
    }
    else {
      uint8_t* data = new uint8_t[4104];        // heap: too large for the stack in RAM1
      ok = sysex.read(data, 4104) == 4104;
      if (ok) send_sysex_bank(snp->channel, data);
      delete[] data;
    }
    sysex.close();
  }
  snprintf(line, sizeof(line), PSTR("%s SENT TO CHANNEL %02d"), snp->voice ? snp->voice_name : snp->bank_name, snp->channel);
  pk_status(0, SNP_STATUS_Y, DISPLAY_WIDTH, ok ? PSTR("DONE") : PSTR("ERROR"), ok ? GREEN : RED, ok ? line : PSTR("CANNOT READ THE BANK FILE"), COLOR_SYSTEXT);
}

FLASHMEM static void handle_touchscreen_send()
{
  int16_t x, y;
  if (!pk_tap(x, y) || !snp) return;
  if (pk_on_button(x, y, 1, 5)) snp_change(-1);
  else if (pk_on_button(x, y, 2, 5)) snp_change(1);
  else if (pk_on_button(x, y, 5, 5)) snp_send();
  else if (y >= SNP_CARD_Y && y < SNP_STATUS_Y) {
    const uint8_t row = (y - SNP_CARD_Y) / (SNP_CARD_H + 5);
    if (row <= snp_row(2)) snp_select(row == snp_row(2) ? 2 : row);
  }
}

FLASHMEM static void snp_page(bool voice)
{
  if (LCDML.FUNC_setup()) {
    delete snp;
    snp = new SendPage();
    snp->voice = voice;
    snp->pool = configuration.dexed[selected_instance_id].pool;
    snp->bank = configuration.dexed[selected_instance_id].bank;
    snp->voice_no = configuration.dexed[selected_instance_id].voice;
    snp->channel = 1;
    snp_read_names();
    encoderDir[ENC_R].reset();
    pk_armed = false;
    pk_page(voice ? PSTR("MIDI SEND VOICE") : PSTR("MIDI SEND BANK"), voice ? PSTR("ONE DX7 VOICE AS SYSEX") : PSTR("32 DX7 VOICES AS SYSEX"));
    snp_draw_card(0);
    snp_draw_card(1);
    snp_draw_card(2);
    snp_draw_buttons();
    snp_status();
    registerTouchHandler(handle_touchscreen_send);
  }
  if (LCDML.FUNC_loop()) {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) snp_change(e.dir * e.speed);
    if (e.pressed) {
      if (snp->field == 2) snp_send();
      else snp_select(snp->field == 0 && snp->voice ? 1 : 2);
    }
  }
  if (LCDML.FUNC_close()) {
    unregisterTouchHandler();
    delete snp;
    snp = nullptr;
    encoderDir[ENC_R].reset();
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void UI_func_sysex_send_bank(uint8_t param) { snp_page(false); }
FLASHMEM void UI_func_sysex_send_voice(uint8_t param) { snp_page(true); }
