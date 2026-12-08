import { ArrowUpRight, Plus } from 'lucide-react'
import { FAQS, REPO_URL } from '../data'
import { SectionHeading } from './ui'

export function FAQ() {
  return (
    <section className="section" id="faq">
      <div className="container faq">
        <div className="faq__intro">
          <SectionHeading kicker="Questions" title="The fine print" />
          <p>
            Something else?{' '}
            <a href={`${REPO_URL}/issues`} target="_blank" rel="noreferrer" className="text-link">
              Open an issue <ArrowUpRight size={14} aria-hidden="true" />
            </a>
            . The{' '}
            <a href={`${REPO_URL}/blob/main/CHANGELOG-FORK.md`} target="_blank" rel="noreferrer" className="text-link">
              fork changelog <ArrowUpRight size={14} aria-hidden="true" />
            </a>{' '}
            has the full history.
          </p>
        </div>

        <div className="accordion">
          {FAQS.map((item, index) => (
            <details key={item.q} name="faq" open={index === 0}>
              <summary>
                <span>{item.q}</span>
                <Plus size={18} aria-hidden="true" />
              </summary>
              <p>{item.a}</p>
            </details>
          ))}
        </div>
      </div>
    </section>
  )
}
