/*
 * config.js — Clay definition of the settings page.
 *
 * Each messageKey must be listed in package.json and is read on the
 * watch in src/c/settings.c. Select values are sent as strings and parsed
 * there, so the numbers here needs to match the enums in theme.h / settings.h.
 * WEATHER_INTERVAL and COMPLICATION_INTERVAL are also read on the phone
 * (weather.js, complication.js), from Clay's stored settings: they are
 * how often the phone tells the watch the weather and the complication.
 *
 * The Time, Time Steel and Time Round have no heart rate sensor, and no
 * room in the scene for last night's sleep: SCENE_BIG keeps those two
 * settings off their page.
 */

var SCENE_BIG = ['NOT_PLATFORM_BASALT', 'NOT_PLATFORM_CHALK'];

module.exports = [
  { type: 'heading', defaultValue: 'Initiative' },

  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Look' },
      {
        type: 'select', messageKey: 'THEME', label: 'Theme', defaultValue: '0',
        options: [
          { label: 'Parchment', value: '0' },
          { label: 'Midnight', value: '1' },
          { label: 'Blood Moon', value: '2' },
          { label: 'Frostfell', value: '3' }
        ]
      },
      {
        type: 'select', messageKey: 'DICE_STYLE', label: 'Dice', defaultValue: '0',
        description: 'Match the theme, or pick your own.',
        options: [
          { label: 'Match theme', value: '0' },
          { label: 'Bone', value: '1' },
          { label: 'Silver', value: '2' },
          { label: 'Ice', value: '3' },
          { label: 'Obsidian', value: '4' },
          { label: 'Ruby', value: '5' },
          { label: 'Sapphire', value: '6' },
          { label: 'Emerald', value: '7' }
        ]
      },
      {
        type: 'select', messageKey: 'FAMILIAR', label: 'Familiar', defaultValue: '0',
        description: 'Sits on the banner while your phone is connected.',
        options: [
          { label: 'Raven', value: '0' },
          { label: 'Owl', value: '1' },
          { label: 'Cat', value: '2' },
          { label: 'Bat', value: '3' },
          { label: 'Fox', value: '4' },
          { label: 'Frog', value: '5' }
        ]
      },
      {
        type: 'select', messageKey: 'ADVENTURER', label: 'Adventurer', defaultValue: '0',
        description: 'Walks the trail as your steps increase.',
        options: [
          { label: 'Mage', value: '0' },
          { label: 'Fighter', value: '1' },
          { label: 'Ranger', value: '2' },
          { label: 'Rogue', value: '3' },
          { label: 'Cleric', value: '4' },
          { label: 'Bard', value: '5' }
        ]
      }
    ]
  },

  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Rolling' },
      {
        type: 'radiogroup', messageKey: 'AUTO_ROLL', label: 'Throw the dice automatically', defaultValue: '1',
        description: 'A throw sends all the dice across the tray. When off, a die that changes just tips onto its new face. Throwing uses more battery.',
        options: [
          { label: 'Never', value: '0' },
          { label: 'Every hour', value: '1' },
          { label: 'Every minute', value: '2' }
        ]
      },
      {
        type: 'toggle', messageKey: 'ROLL_ON_SHAKE', label: 'Roll the dice when you flick your wrist', defaultValue: true
      },
      {
        type: 'toggle', messageKey: 'FLICK_D20', label: 'Roll a random D20 first', defaultValue: true,
        description: 'On a flick, roll a D20! Shows the result before the dice roll back to the time. Needs the toggle above.'
      },
      {
        type: 'toggle', messageKey: 'LOW_POWER', label: 'Stop rolling when the battery is low', defaultValue: true,
        description: 'Overrides the toggles above: no dice rolls at 20% battery or below.'
      }
    ]
  },

  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Scene' },
      { type: 'text', defaultValue: 'Hide displays you don\'t use.' },
      {
        type: 'radiogroup', messageKey: 'HEART_RATE', label: 'Heart rate', defaultValue: '0',
        capabilities: SCENE_BIG,
        description: 'Update HR up to every minute, on every change (eg when in a workout), or hide entirely',
        options: [
          { label: 'Max once per minute', value: '0' },
          { label: 'Any change', value: '1' },
          { label: 'Hide', value: '2' }
        ]
      },
      {
        type: 'select', messageKey: 'WEATHER_INTERVAL', label: 'Weather', defaultValue: '60',
        description: 'How often to check the weather. It comes from the Pebble app\'s weather, for your first location there, or from Open-Meteo if the app has none.',
        options: [
          { label: 'Hide', value: '0' },
          { label: 'Every 15 minutes', value: '15' },
          { label: 'Every 30 minutes', value: '30' },
          { label: 'Every hour', value: '60' },
          { label: 'Every 2 hours', value: '120' },
          { label: 'Every 4 hours', value: '240' }
        ]
      },
      {
        type: 'select', messageKey: 'COMPLICATION_INTERVAL', label: 'Complication', defaultValue: '0',
        description: 'Leads the banner with the first of your complications that fits, in place of the day count. Choose them in the Pebble app: Settings, Plugins, Complications. Needs Pebble app 2.0 or later.',
        options: [
          { label: 'Off', value: '0' },
          { label: 'Update every 5 minutes', value: '5' },
          { label: 'Update every 15 minutes', value: '15' },
          { label: 'Update every 30 minutes', value: '30' },
          { label: 'Update every hour', value: '60' }
        ]
      },
      {
        type: 'toggle', messageKey: 'SHOW_SLEEP', label: 'Last night\'s sleep', defaultValue: true,
        capabilities: SCENE_BIG
      }
    ]
  },

  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Units' },
      {
        type: 'radiogroup', messageKey: 'HOUR_MODE', label: 'Hours', defaultValue: '0',
        options: [
          { label: 'Follow watch setting', value: '0' },
          { label: '12-hour', value: '1' },
          { label: '24-hour', value: '2' }
        ]
      },
      {
        type: 'toggle', messageKey: 'ALWAYS_D20', label: 'Use a D20 for 12-hour time', defaultValue: false,
        description: 'Shows the hour on a D20 (instead of a D12).'
      },
      {
        type: 'radiogroup', messageKey: 'TEMP_UNIT', label: 'Temperature', defaultValue: '0',
        options: [
          { label: 'Celsius (°C)', value: '0' },
          { label: 'Fahrenheit (°F)', value: '1' }
        ]
      },
      {
        type: 'radiogroup', messageKey: 'DISTANCE_UNIT', label: 'Journey', defaultValue: '0',
        options: [
          { label: 'Steps', value: '0' },
          { label: 'Kilometres', value: '1' },
          { label: 'Miles', value: '2' }
        ]
      },
      {
        type: 'slider', messageKey: 'STEP_GOAL', label: 'Daily step goal',
        defaultValue: 10000, min: 1000, max: 30000, step: 500
      }
    ]
  },

  { type: 'submit', defaultValue: 'Save' }
];
