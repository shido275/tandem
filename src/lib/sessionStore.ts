import type { Project } from '../types'

const DB_NAME = 'tandem-workstation'
const DB_VERSION = 1
const STATE_STORE = 'state'
const BUFFER_STORE = 'buffers'
const PROJECT_KEY = 'current-project'

export interface StoredBuffer {
  key: string
  data: ArrayBuffer
  type: string
}

interface StoredProject extends Project {
  savedAt: number
}

let databasePromise: Promise<IDBDatabase> | null = null

function openDatabase(): Promise<IDBDatabase> {
  if (databasePromise) return databasePromise
  databasePromise = new Promise((resolve, reject) => {
    if (!('indexedDB' in window)) {
      reject(new Error('IndexedDB is not available.'))
      return
    }
    const request = indexedDB.open(DB_NAME, DB_VERSION)
    request.onupgradeneeded = () => {
      const database = request.result
      if (!database.objectStoreNames.contains(STATE_STORE)) {
        database.createObjectStore(STATE_STORE)
      }
      if (!database.objectStoreNames.contains(BUFFER_STORE)) {
        database.createObjectStore(BUFFER_STORE, { keyPath: 'key' })
      }
    }
    request.onsuccess = () => resolve(request.result)
    request.onerror = () => reject(request.error ?? new Error('Could not open session storage.'))
  })
  return databasePromise
}

function requestResult<T>(request: IDBRequest<T>): Promise<T> {
  return new Promise((resolve, reject) => {
    request.onsuccess = () => resolve(request.result)
    request.onerror = () => reject(request.error ?? new Error('Session storage request failed.'))
  })
}

function transactionDone(transaction: IDBTransaction): Promise<void> {
  return new Promise((resolve, reject) => {
    transaction.oncomplete = () => resolve()
    transaction.onerror = () =>
      reject(transaction.error ?? new Error('Session storage transaction failed.'))
    transaction.onabort = () =>
      reject(transaction.error ?? new Error('Session storage transaction stopped.'))
  })
}

export async function loadStoredSession(): Promise<{
  project: Project | null
  buffers: StoredBuffer[]
}> {
  const database = await openDatabase()
  const transaction = database.transaction([STATE_STORE, BUFFER_STORE], 'readonly')
  const done = transactionDone(transaction)
  const projectRequest = transaction.objectStore(STATE_STORE).get(PROJECT_KEY) as IDBRequest<
    StoredProject | undefined
  >
  const buffersRequest = transaction.objectStore(BUFFER_STORE).getAll() as IDBRequest<
    StoredBuffer[]
  >
  const [stored, buffers] = await Promise.all([
    requestResult(projectRequest),
    requestResult(buffersRequest),
  ])
  await done
  return {
    project: stored ?? null,
    buffers: Array.isArray(buffers) ? buffers : [],
  }
}

export async function saveProjectToStore(project: Project): Promise<void> {
  const database = await openDatabase()
  const transaction = database.transaction(STATE_STORE, 'readwrite')
  const record: StoredProject = { ...project, savedAt: Date.now() }
  transaction.objectStore(STATE_STORE).put(record, PROJECT_KEY)
  await transactionDone(transaction)
}

export async function clearStoredSession(): Promise<void> {
  const database = await openDatabase()
  const transaction = database.transaction([STATE_STORE, BUFFER_STORE], 'readwrite')
  transaction.objectStore(STATE_STORE).clear()
  transaction.objectStore(BUFFER_STORE).clear()
  await transactionDone(transaction)
}

export async function saveBufferToStore(key: string, data: ArrayBuffer, type: string): Promise<void> {
  const database = await openDatabase()
  const transaction = database.transaction(BUFFER_STORE, 'readwrite')
  const record: StoredBuffer = { key, data, type }
  transaction.objectStore(BUFFER_STORE).put(record)
  await transactionDone(transaction)
}
