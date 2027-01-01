// Version in the source tree. The SDK release is still a draft.
export const release = '0.5.0'

export const guide = [
  { text: 'Start', collapsed: true, items: [
    { text: 'Overview', link: '/guide/' },
    { text: 'Installation', link: '/guide/installation' },
    { text: 'Quick start', link: '/guide/quick-start' },
    { text: 'Your first game', link: '/guide/quick-start' },
    { text: 'Your first phone game', link: '/guide/phone-game' },
    { text: 'Projects and commands', link: '/guide/project' },
    { text: 'Rook for game code', link: '/guide/language' }
  ] },
  { text: 'Core', collapsed: true, items: [
    { text: 'The game loop', link: '/guide/game-loop' },
    { text: 'Scenes', link: '/guide/scenes' },
    { text: 'Scene graph', link: '/guide/nodes' },
    { text: 'Window and display', link: '/guide/window' },
    { text: 'Assets', link: '/guide/assets' },
    { text: 'Compressed textures', link: '/guide/textures' },
    { text: 'Data tables', link: '/guide/tables' },
    { text: 'Save data', link: '/guide/save-data' },
    { text: 'Signals', link: '/guide/signals' },
    { text: 'Timers and coroutines', link: '/guide/timers' },
    { text: 'Game state', link: '/guide/state' },
    { text: 'Math and random', link: '/guide/math' }
  ] },
  { text: '2D graphics', collapsed: true, items: [
    { text: 'Drawing', link: '/guide/drawing' },
    { text: 'Transforms and blending', link: '/guide/transforms' },
    { text: 'Sprites', link: '/guide/sprites' },
    { text: 'Animation clips', link: '/guide/animation' },
    { text: 'Tweens and timelines', link: '/guide/tweens' },
    { text: 'Tile maps', link: '/guide/tiles' },
    { text: 'Levels from Tiled and LDtk', link: '/guide/level-editors' },
    { text: '2D camera', link: '/guide/camera' },
    { text: 'Collisions', link: '/guide/collisions' },
    { text: 'Pathfinding', link: '/guide/pathfinding' },
    { text: 'Text and fonts', link: '/guide/text' },
    { text: '2D particles', link: '/guide/particles' },
    { text: 'Filters and masks', link: '/guide/filters' },
    { text: 'Light and shadow', link: '/guide/lighting-2d' }
  ] },
  { text: 'Input', collapsed: true, items: [
    { text: 'Keyboard and mouse', link: '/guide/keyboard-mouse' },
    { text: 'Actions and gamepads', link: '/guide/actions' },
    { text: 'Touch', link: '/guide/touch' },
    { text: 'Hover, click and drag', link: '/guide/pointing' },
    { text: 'Typing and device', link: '/guide/device' }
  ] },
  { text: 'Interface and sound', collapsed: true, items: [
    { text: 'User interface', link: '/guide/ui' },
    { text: 'Controls', link: '/guide/ui-controls' },
    { text: 'Layout and themes', link: '/guide/ui-layout' },
    { text: 'Windows, forms and game controls', link: '/guide/ui-parts' },
    { text: 'Code editor', link: '/guide/ui-code' },
    { text: 'Interfaces from files', link: '/guide/ui-files' },
    { text: 'Data in interfaces', link: '/guide/ui-data' },
    { text: 'Style sheets', link: '/guide/ui-styles' },
    { text: 'Sound and music', link: '/guide/audio' },
    { text: 'Several languages', link: '/guide/localization' }
  ] },
  { text: '3D graphics', collapsed: true, items: [
    { text: 'Your first 3D scene', link: '/guide/3d-start' },
    { text: '3D objects', link: '/guide/3d-nodes' },
    { text: 'Meshes and models', link: '/guide/models' },
    { text: 'Moving characters', link: '/guide/3d-animation' },
    { text: 'Materials', link: '/guide/materials' },
    { text: 'Lights', link: '/guide/lights' },
    { text: 'Sky, fog and shadows', link: '/guide/sky' },
    { text: '3D cameras', link: '/guide/3d-cameras' },
    { text: 'Rays and picking', link: '/guide/3d-picking' },
    { text: '3D particles', link: '/guide/3d-particles' },
    { text: 'Large levels', link: '/guide/3d-levels' },
    { text: 'Effects and render targets', link: '/guide/effects' },
    { text: 'Passes and pixels', link: '/guide/passes' },
    { text: '3D math', link: '/guide/3d-math' },
    { text: '3D without a scene', link: '/guide/3d-low-level' }
  ] },
  { text: 'Shaders', collapsed: true, items: [
    { text: 'Write a shader', link: '/guide/shaders' },
    { text: 'Shaders in depth', link: '/guide/shaders-advanced' },
    { text: 'Kernels', link: '/guide/shaders-kernels' },
    { text: 'RKSL reference', link: '/guide/rksl' }
  ] },
  { text: 'Online', collapsed: true, items: [
    { text: 'Networking', link: '/guide/networking' },
    { text: 'Multiplayer', link: '/guide/multiplayer' }
  ] },
  { text: 'Quality', collapsed: true, items: [
    { text: 'Tests and replays', link: '/guide/testing' },
    { text: 'Debugging and hot reload', link: '/guide/debugging' },
    { text: 'Performance', link: '/guide/performance' },
    { text: 'Reading frame times', link: '/guide/frame-times' },
    { text: 'Troubleshooting', link: '/guide/troubleshooting' }
  ] },
  { text: 'Publish', collapsed: true, items: [
    { text: 'Platforms', link: '/guide/platforms' },
    { text: 'Desktop', link: '/guide/desktop' },
    { text: 'Web', link: '/guide/web' },
    { text: 'Android', link: '/guide/android' },
    { text: 'Release on Google Play', link: '/guide/android-release' },
    { text: 'Java and Kotlin', link: '/guide/android-java' },
    { text: 'Release checklist', link: '/guide/checklist' },
    { text: 'Packages', link: '/guide/packages' },
    { text: 'Plugins', link: '/guide/plugins' }
  ] },
  { text: 'Look up', collapsed: true, items: [
    { text: 'Recipes', link: '/guide/recipes' },
    { text: 'Commands', link: '/guide/commands' },
    { text: 'rook.json', link: '/guide/manifest' },
    { text: 'Questions and answers', link: '/guide/faq' }
  ] },
  { text: 'More', collapsed: true, items: [
    { text: 'How Castrel works', link: '/guide/how-it-works' },
    { text: 'Example games', link: '/guide/example-games' },
    { text: 'Runner walkthrough', link: '/reference/runner' },
    { text: 'Engine guide', link: '/reference/engine-guide' },
    { text: 'SDK contents', link: '/reference/sdk' },
    { text: 'Performance reports', link: '/reference/performance' }
  ] }
]
