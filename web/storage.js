// SDL_GetPrefPath() returns directories under /libsdl. Keep them in IndexedDB, so saved games
// survive a reload. Pages without storage, such as private windows, still play.
Module['preRun'] = [].concat(Module['preRun'] || [], () => {
  addRunDependency('castrel-saves');
  const ready = () => removeRunDependency('castrel-saves');
  try {
    FS.mkdirTree('/libsdl');
    FS.mount(IDBFS, { autoPersist: true }, '/libsdl');
    FS.syncfs(true, (error) => {
      if (error) console.warn('[castrel] Saved games are unavailable:', error);
      ready();
    });
  } catch (error) {
    console.warn('[castrel] Saved games are unavailable:', error);
    ready();
  }
});
