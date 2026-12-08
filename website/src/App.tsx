import { Header } from './components/Header'
import { Hero } from './components/Hero'
import { Worlds } from './components/Worlds'
import { Story } from './components/Story'
import { Rebuilt } from './components/Rebuilt'
import { Install } from './components/Install'
import { FAQ } from './components/FAQ'
import { Footer } from './components/Footer'

export default function App() {
  return (
    <>
      <a href="#main" className="skip-link">Skip to content</a>
      <Header />
      <main id="main">
        <Hero />
        <Worlds />
        <Story />
        <Rebuilt />
        <Install />
        <FAQ />
      </main>
      <Footer />
    </>
  )
}
