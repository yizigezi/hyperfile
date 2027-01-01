import { fs } from './FileSystem/FileSystem.js'

export async function readBinary(path) {
  return fs.readBinary(path)
}

export async function readBookSource(path) {
  return readBinary(path)
}
