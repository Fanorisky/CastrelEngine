const arrows = [['ArrowLeft', '←', 'Left'], ['ArrowRight', '→', 'Right']]
const orbit = [...arrows, ['ArrowUp', '↑', 'Up'], ['ArrowDown', '↓', 'Down']]
const tree = 'https://github.com/Fanorisky/CastrelEngine/tree/main/examples/'

// `keys` become on-screen buttons on touch devices.
export const games = {
}

export const samples = {
  sprites: {
    title: 'Sprites', text: 'Animate a sprite sheet and move it with an input map.',
    help: 'Left and Right to run, Space to jump', keys: [...arrows, ['Space', 'Jump', 'Jump']],
    modules: ['game', 'game.input']
  },
  particles: {
    title: 'Particles', text: 'Emit sparks that change color and size over their lifetime.',
    help: 'Hold the mouse button or a finger to move the emitter', keys: [],
    modules: ['game.particles', 'game.graphics']
  },
  tweens: {
    title: 'Tweens', text: 'Compare six easing curves over the same distance and time.',
    help: 'Runs by itself', keys: [], modules: ['game.animation']
  },
  'scene-graph': {
    title: 'Scene graph', text: 'Attach moons to planets. Each child follows its parent.',
    help: 'Runs by itself', keys: [], modules: ['game']
  },
  camera: {
    title: 'Camera', text: 'Follow a ship smoothly, zoom in, and shake the view.',
    help: 'Left and Right to steer, Up to zoom, Space to shake',
    keys: [...arrows, ['ArrowUp', 'Zoom', 'Zoom'], ['Space', 'Shake', 'Shake']], modules: ['game.camera', 'game.math']
  },
  interface: {
    title: 'Interface', text: 'Connect a slider, a check box and a button to a drawing.',
    help: 'Use the mouse, or Tab and the arrow keys', keys: [], modules: ['game.ui']
  },
  coroutines: {
    title: 'Coroutines', text: 'Write a timed sequence as ordinary code that pauses between ticks.',
    help: 'Runs by itself, with sound', keys: [], modules: ['game.tasks']
  },
  'lights-3d': {
    title: 'Lights in 3D', text: 'Light three PBR shapes with colored lamps, then add bloom.',
    help: 'Runs by itself', keys: [], modules: ['three.scene', 'three.material', 'three.light', 'three.effects']
  }
}
