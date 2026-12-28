declare module 'virtual:commands' {
  const commands: {
    ours: { command: string; text: string }[]
    hlae: { command: string; available: string }[]
    missing: { name: string; text: string }[]
  }
  export default commands
}
