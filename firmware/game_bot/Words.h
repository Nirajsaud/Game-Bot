// Words.h - what Game Bot says. Edit freely, then upload.
//
// Only plain English letters, numbers and punctuation show up on the screen. \x03 draws a heart.
#pragma once
#include <Arduino.h>

// What the pet calls itself when it hatches.
const char PET_NAME[] = "Game Bot";

// Double-tap Game Bot's head and it shows a note, never the same one twice in a row. Most are in Notes.h.
// These are always available, or stay hidden until Game Bot has been petted that many times: it says when
// one unlocks, and a tap opens it. Pet counts that can unlock a note: 10, 25, 50, 100, 200, 300, 400,
// 500, 750, 1000, 1500, 2000... Keep each under about 120 characters; \n starts a new line.
struct Note {
  uint16_t afterPets;
  const char* text;
};
const Note NOTES[] = {
    {0, "Hi! Tap me twice any time for a note."},
    {0, "Game Bot says: you're doing great."},
    {0, "Beep boop. Drink some water."},
    {25, "25 pets!\nMy head is very shiny now."},
    {50, "50 pets!\nWe are officially friends. \x03"},
    {100, "100 pets!\nI told the other robots about you."},
    {200, "200 pets!\nYou have excellent taste in robots."},
    {400, "400 pets!\nI may never need charging again."},
};
const uint8_t NOTE_COUNT = sizeof(NOTES) / sizeof(NOTES[0]);

// Now and then Game Bot says one of these in a little speech bubble, on its own or after a pet.
// Keep each under 20 characters.
const char* const SAYINGS[] = {
    "hi there!", "pat me?", "beep boop", "you're back!", "hehe", "boop!",
    "what's that?", "more pats please", "play a game?", "nice day!", "la la la", "I like it here",
};
const uint8_t SAYING_COUNT = sizeof(SAYINGS) / sizeof(SAYINGS[0]);
