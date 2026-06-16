export default {
  name: 'rook',
  scopeName: 'source.rook',
  patterns: [
    { name: 'comment.line.double-slash.rook', match: '//.*$' },
    { name: 'comment.block.rook', begin: '/\\*', end: '\\*/' },
    { name: 'string.quoted.double.rook', begin: '"', end: '"', patterns: [
      { name: 'constant.character.escape.rook', match: '\\\\.' },
      { name: 'variable.interpolation.rook', match: '\\$\\{[^}]*\\}' }
    ] },
    { name: 'constant.numeric.rook', match: '\\b(?:0x[0-9a-fA-F]+|[0-9]+(?:\\.[0-9]+)?)\\b' },
    { name: 'constant.language.rook', match: '\\b(?:true|false|null)\\b' },
    { name: 'keyword.control.rook', match: '\\b(?:comptime|const|coroutine|enum|extern|import|implements|mut|operator|private|as|namespace|class|extends|struct|interface|trait|fn|constructor|async|await|yield|override|static|let|var|return|if|else|for|in|while|match|break|continue|new|test)\\b' },
    { name: 'support.type.rook', match: '\\b(?:Int|Float|Float32|Bool|String|Bytes|Task|Void|App|Scene|Node2D|Vec2)\\b' }
  ]
}

export const rksl = {
  name: 'rksl',
  scopeName: 'source.rksl',
  patterns: [
    { name: 'comment.line.double-slash.rksl', match: '//.*$' },
    { name: 'string.quoted.double.rksl', match: '"[^"]*"' },
    { name: 'constant.numeric.rksl', match: '\\b(?:0x[0-9a-fA-F]+|[0-9]+(?:\\.[0-9]+)?)\\b' },
    { name: 'constant.language.rksl', match: '\\b(?:true|false)\\b' },
    { name: 'keyword.control.rksl', match: '\\b(?:apply|barrier|break|buffer|compute|const|continue|discard|else|extends|final|fn|for|fragment|if|image|import|in|instance|kernel|let|module|option|return|shader|shared|struct|test|uniform|var|varying|vertex|while|workgroup)\\b' },
    { name: 'support.type.rksl', match: '\\b(?:Bool|Float|Int|Vec[234]|IVec[234]|Mat[34]|Sampler2D|SpriteInput|SpriteVertex|ScreenInput|SurfaceInput|SurfaceVertex|Surface)\\b' }
  ]
}
