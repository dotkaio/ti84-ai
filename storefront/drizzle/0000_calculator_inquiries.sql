CREATE TABLE `inquiries` (
	`request_id` text PRIMARY KEY NOT NULL,
	`email` text NOT NULL,
	`quantity` integer NOT NULL,
	`message` text DEFAULT '' NOT NULL,
	`created_at` text DEFAULT CURRENT_TIMESTAMP NOT NULL
);
