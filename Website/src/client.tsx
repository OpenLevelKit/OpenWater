import { hydrateRoot } from 'react-dom/client'
import { App } from './App'
import type { Payload } from './catalog'
import './styles.css'

const data: Payload = JSON.parse(document.querySelector('#page-data')!.textContent!)
const article = document.querySelector('[data-guide]')?.innerHTML
hydrateRoot(document.getElementById('root')!, <App {...data} article={article} />)
