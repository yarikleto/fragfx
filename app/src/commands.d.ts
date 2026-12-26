declare module 'virtual:commands' {
  const commands: {
    ours: { command: string; text: string }[]
    /** HLAE commands that we have a counterpart for. `available` is a command of ours. */
    hlae: { command: string; available: string }[]
    missing: { name: string; text: string }[]
  }
  export default commands
}
