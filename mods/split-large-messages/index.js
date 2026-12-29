// A message that is too long is sent in several ones, instead of Discord's "Your message is too long" window.
// One press of Enter sends five messages at most. The rest stays in the text box: then each press of Enter sends one more.
// A long text that you paste goes to the text box too, instead of becoming a message.txt file (up to 40,000 characters).
// The idea comes from SplitLargeMessages, a BetterDiscord plugin by DevilBro. This is a new implementation.

const { messages } = phoenix;

const PER_ENTER = 5; // from 1 to 5

if (messages.canSplit) messages.setSplit(PER_ENTER);
else console.warn('This version of Discord is not supported yet: long messages are not split');
