#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>


/* Constants for input/output pin manipulation */
#define MOTOR_DIR_PIN1 PB0
#define MOTOR_DIR_PIN2 PB1
#define MOTOR_PWM_PIN PB3
#define STOP_BUTTON_PIN PB5
#define RESUME_BUTTON_PIN PB4
#define PIR_SENSOR_PIN PD3

/* Global variables for the time value displayed on the 7-segment display */
volatile unsigned char sec_first_digit = 0;
volatile unsigned char sec_second_digit = 0;
volatile unsigned char min_first_digit = 0;
volatile unsigned char min_second_digit = 0;
volatile unsigned char hour_first_digit = 0;
volatile unsigned char hour_second_digit = 0;

/* Global variable for motor speed (duty cycle) */
 unsigned char duty_cycle = 25;

/* Global variables for system state */
 unsigned char Sensor_detect = 0;
 unsigned char Timer_on = 0;
 unsigned char MotorON = 0;
 unsigned char Stop_pressed = 0;

/* Function prototypes */
void Stop_Treadmill(void);
void Resume_Treadmill(void);
void Timer1_CTC(void);
void TIMER0_PWM_INIT(unsigned int duty_cycle);
void INT1_init(void);
void INT0_Init(void);
void INT2_Init(void);

/* Timer1 Compare Match A interrupt service routine */
ISR(TIMER1_COMPA_vect) {
    sec_first_digit++;                                  // Increment the first digit of seconds
    if (sec_first_digit == 10) {
        sec_first_digit = 0;                            // Reset first digit and increment second digit
        sec_second_digit++;
        if (sec_second_digit == 6) {  
            sec_second_digit = 0;                       // Reset second digit and increment first digit of minutes
            min_first_digit++;
            if (min_first_digit == 10) {
                min_first_digit = 0;                    // Reset first digit and increment second digit of minutes
                min_second_digit++;
                if (min_second_digit == 6) {
                    min_second_digit = 0;               // Reset second digit and increment first digit of hours
                    hour_first_digit++;
                    if (hour_first_digit == 10) {
                        hour_first_digit = 0;           // Reset first digit and increment second digit of hours
                        hour_second_digit++;
                    }
                    if (hour_second_digit == 2 && hour_first_digit == 4) {
                        hour_second_digit = 0;          // Reset hours after 24 hours
                        hour_first_digit = 0;
                    }
                }
            }
        }
    }
}

/* External Interrupt 0 service routine */
ISR(INT0_vect) {
    // Increase motor speed by 25 on each press
    duty_cycle += 25;  
    if (duty_cycle >= 255)        // Ensure not to exceed the maximum value
        PORTB |= (1<<PB3);
    TIMER0_PWM_INIT(duty_cycle);  // Initialize PWM with new duty cycle
}

/* External Interrupt 2 service routine */
ISR(INT2_vect) {
    if (duty_cycle >= 25) {
        duty_cycle -= 25;          // Decrease motor speed by 25
    } else {
        duty_cycle = 0;           // Set to minimum
    }
    TIMER0_PWM_INIT(duty_cycle);  // Initialize PWM with new duty cycle
}

/* External Interrupt 1 */
ISR(INT1_vect) {
    if (Sensor_detect == 1) {
        // Treadmill start logic
        Sensor_detect = !Sensor_detect;  // Toggle sensor detection status
        Timer1_CTC();                    // Initialize Timer1 in CTC mode
        Timer_on = 1;
        MotorON = 1;
        TIMER0_PWM_INIT(duty_cycle);     // Initialize Timer0 for PWM
        INT0_Init();                     // Initialize INT0 for increasing PWM
        INT2_Init();                     // Initialize INT2 for decreasing Motor speed
    } else {
        // Treadmill stop logic
        Sensor_detect = !Sensor_detect;  // Toggle sensor detection status
        Stop_Treadmill();                // Stop Timer1
        Timer_on = 0;                    // Turn off timer
        MotorON = 0;
    }
}
/* Initialize External Interrupt 1 */
void INT1_init(void) {
    MCUCR |= (1 << ISC11);                // Trigger INT1 on the falling edge
    GICR |= (1 << INT1);                  // Enable INT1
    SREG |= (1<<7);                       // Enable global interrupts
}

/* Initialize External Interrupt 0 */
void INT0_Init(void) {
    MCUCR |= (1 << ISC01);    // Trigger INT0 on the falling edge
    GICR |= (1 << INT0);      // Enable INT0
    SREG |= (1<<7);           // Enable global interrupts
    DDRD &= (~(1 << PD2));    // Set PD2 as input
}

/* Initialize External Interrupt 2 */
void INT2_Init(void) {
    GICR |= (1 << INT2);      // Enable INT2
    MCUCSR |= (1 << ISC2);    // Rising edge of INT2
    SREG |= (1<<7);           // Enable global interrupts
}

/* Initialize Timer1 in CTC mode */
void Timer1_CTC(void) {
    TCCR1B |= (1 << WGM12) | (1 << CS10) | (1 << CS12);  // CTC mode with prescaler of 1024
    TCNT1 = 0;                                           // Initialize counter
    OCR1A = 1000;                                        // Set compare value for 1 second interval (1MHz / 1024)
    TIMSK |= (1 << OCIE1A);                              // Enable Timer1 compare match A interrupt
    SREG |= (1<<7);                                      // Enable global interrupts
}

/* Stop the treadmill by stopping Timer1 */
void Stop_Treadmill(void) {
    TCCR1B &= ~((1 << CS10) | (1 << CS12));              // No clock source (Timer/Counter stopped)
    MotorON = 0;  // Turn off the motor
}

/* Resume the treadmill by restarting Timer1 */
void Resume_Treadmill(void) {
    TCCR1B |= (1 << CS10) | (1 << CS12);                // Start Timer1 with prescaler 1024
    MotorON = 1;  // Turn on the motor
}

/* Initialize Timer0 for PWM */
void TIMER0_PWM_INIT(unsigned int duty_cycle) {
    TCNT0 = 0;  // Initialize counter
    TCCR0 |= (1<< WGM00) | (1 << WGM01) | (1 << CS01) | (1 << COM01);  // Fast PWM, prescaler /8, non-inverting mode
    OCR0 = duty_cycle;                                                 // Set initial duty cycle
    PORTB |= (1 << MOTOR_DIR_PIN1);                                    // Set PB0 for motor direction
}

/* Main function */
int main(void) {
    DDRD &= ~(1 << PIR_SENSOR_PIN);         // Set PIR sensor pin as input
    DDRC |= 0x0F;                           // Set first 4 pins of PORTC as output for 7-segment display
    PORTC &= 0xF0;                          // Clear lower 4 bits of PORTC
    DDRA |= 0x3F;                           // Set first 6 pins of PORTA as output to enable 7-segment display
    PORTA = 0x00;                           // Initialize PORTA to 0
    DDRB &= ~((1 << STOP_BUTTON_PIN) | (1 << RESUME_BUTTON_PIN));                  // Make stop and resume button pins as INPUT
    DDRB |= (1 << MOTOR_DIR_PIN1) | (1 << MOTOR_DIR_PIN2) | (1 << MOTOR_PWM_PIN);  // Set motor control pins as OUTPUT

    INT1_init();  // Initialize INT1

    while (1) {
        if (MotorON) {
            PORTB |= (1 << MOTOR_DIR_PIN1);   // Set direction pin
            PORTB &= ~(1 << MOTOR_DIR_PIN2);  // Clear opposite direction pin
        } else {
            PORTB &= ~((1 << MOTOR_DIR_PIN1) | (1 << MOTOR_DIR_PIN2));  // Clear both direction pins
        }
        
        if (Timer_on) {
            // Display time on the 7-segment display
            PORTA = (PORTA & 0xC0) | (1 << 5);
            PORTC = (PORTC & 0xF0) | (sec_first_digit & 0x0F);
            _delay_ms(2);

            PORTA = (PORTA & 0xC0) | (1 << 4);
            PORTC = (PORTC & 0xF0) | (sec_second_digit & 0x0F);
            _delay_ms(2);

            PORTA = (PORTA & 0xC0) | (1 << 3);
            PORTC = (PORTC & 0xF0) | (min_first_digit & 0x0F);
            _delay_ms(2);

            PORTA = (PORTA & 0xC0) | (1 << 2);
            PORTC = (PORTC & 0xF0) | (min_second_digit & 0x0F);
            _delay_ms(2);

            PORTA = (PORTA & 0xC0) | (1 << 1);
            PORTC = (PORTC & 0xF0) | (hour_first_digit & 0x0F);
            _delay_ms(2);

            PORTA = (PORTA & 0xC0) | (1 << 0);
            PORTC = (PORTC & 0xF0) | (hour_second_digit & 0x0F);
            _delay_ms(2);

            OCR0 = duty_cycle;  // Update the duty cycle of PWM
        }
        
        if (PINB & (1 << STOP_BUTTON_PIN)) {
            Stop_Treadmill();         // Stop the treadmill if the stop button is pressed
            Stop_pressed = 1;
            duty_cycle = 0;           // Reset duty cycle to 0
        } else if (PINB & (1 << RESUME_BUTTON_PIN) && Stop_pressed) {
            Resume_Treadmill();       // Resume the treadmill if the resume button is pressed
            Stop_pressed = 0;
            duty_cycle = 25;          // Set duty cycle back to initial value
        }
    }
}
